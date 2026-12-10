// Polyphonic subtractive synth with General MIDI style patches and
// synthesised drums.
//
// Each voice is an oscillator (band-limited saw/square, triangle, sine or
// noise) through a two-pole lowpass filter whose cutoff follows the
// amplitude envelope, so notes are bright at the start and mellow as they
// fade. Drums (MIDI channel 10) are a pitch-swept sine plus filtered noise,
// shaped per drum note.
//
// MIDI handlers run in the main loop and the renderer in the audio DMA
// interrupt, so handlers that change voices do so with interrupts off.

#include "synth.h"

#include <math.h>
#include <string.h>

#include "audio.h"
#include "stm32g4xx.h"

#define NUM_VOICES   24
#define DRUM_CHANNEL 9
#define PI_F         3.14159265f

// Master level before the limiter. Loud passages of a full arrangement peak
// around 1.3, which the limiter brings back under full scale.
#define MASTER_GAIN  0.5f

// Peak DAC swing either side of mid-scale. The buffered DAC output only
// reaches to within about 0.2 V of the rails (about 250 codes).
#define DAC_SWING    1800.0f

// Level at which a fading voice is considered silent (-80 dB)
#define SILENT       0.0001f

// Message counts, readable with gdb: print synth_stats
struct {
  uint32_t note_on;
  uint32_t note_off;
  uint32_t control_change;
  uint32_t program_change;
  uint32_t pitch_bend;
  uint32_t voices_stolen;
} volatile synth_stats;

//--------------------------------------------------------------------+
// Patches
//--------------------------------------------------------------------+

typedef enum { WAVE_SINE, WAVE_TRIANGLE, WAVE_SAW, WAVE_SQUARE, WAVE_NOISE } wave_t;

typedef struct {
  wave_t wave;
  float attack;     // seconds to full level
  float decay;      // seconds to fall (most of the way) to the sustain level
  float sustain;    // 0..1
  float release;    // seconds to fade after note off
  float cutoff;     // filter cutoff in Hz at zero envelope
  float cutoff_env; // extra cutoff in Hz at full envelope
  float gain;
} patch_t;

// One patch per General MIDI family of 8 programs
static patch_t const family_patches[16] = {
  //  wave           att     dec    sus   rel    cutoff  env    gain
  { WAVE_SAW,      0.002f, 1.50f, 0.00f, 0.30f,  500.f, 3500.f, 0.9f }, // piano
  { WAVE_TRIANGLE, 0.001f, 0.80f, 0.00f, 0.40f, 2000.f, 4000.f, 0.9f }, // chromatic percussion
  { WAVE_TRIANGLE, 0.005f, 0.05f, 1.00f, 0.05f, 4000.f,    0.f, 0.6f }, // organ
  { WAVE_SAW,      0.002f, 1.00f, 0.15f, 0.20f,  700.f, 3000.f, 0.8f }, // guitar
  { WAVE_SAW,      0.002f, 0.60f, 0.50f, 0.08f,  250.f, 1200.f, 1.1f }, // bass
  { WAVE_SAW,      0.080f, 0.40f, 0.80f, 0.30f, 1500.f,  800.f, 0.5f }, // strings
  { WAVE_SAW,      0.060f, 0.40f, 0.80f, 0.30f, 1500.f,  800.f, 0.5f }, // ensemble
  { WAVE_SAW,      0.030f, 0.20f, 0.80f, 0.12f,  900.f, 2500.f, 0.7f }, // brass
  { WAVE_SQUARE,   0.020f, 0.10f, 0.90f, 0.10f, 1200.f, 1500.f, 0.6f }, // reed
  { WAVE_TRIANGLE, 0.030f, 0.10f, 0.90f, 0.10f, 3000.f,    0.f, 0.7f }, // pipe
  { WAVE_SQUARE,   0.005f, 0.10f, 0.80f, 0.10f, 2000.f, 2000.f, 0.5f }, // synth lead
  { WAVE_SAW,      0.300f, 0.50f, 0.80f, 0.60f,  800.f,  600.f, 0.5f }, // synth pad
  { WAVE_SAW,      0.050f, 0.50f, 0.60f, 0.50f, 1500.f, 1500.f, 0.5f }, // synth effects
  { WAVE_TRIANGLE, 0.002f, 0.60f, 0.00f, 0.30f, 2500.f, 2500.f, 0.8f }, // ethnic
  { WAVE_SINE,     0.001f, 0.30f, 0.00f, 0.20f, 5000.f,    0.f, 0.9f }, // percussive
  { WAVE_NOISE,    0.010f, 0.50f, 0.30f, 0.30f, 2000.f, 2000.f, 0.4f }, // sound effects
};

// Programs that differ enough from their family to need their own patch
static patch_t const patch_muted_guitar =
  { WAVE_SAW,      0.002f, 0.15f, 0.00f, 0.05f,  400.f, 1800.f, 0.9f };
static patch_t const patch_drive_guitar =
  { WAVE_SQUARE,   0.003f, 0.80f, 0.60f, 0.15f, 1200.f, 2500.f, 0.45f };

static patch_t const *patch_for(uint8_t program) {

  switch (program) {

    case 28: return &patch_muted_guitar;
    case 29: // overdriven guitar
    case 30: // distortion guitar
      return &patch_drive_guitar;
    default: return &family_patches[program >> 3];

  }

}

//--------------------------------------------------------------------+
// State
//--------------------------------------------------------------------+

typedef struct {
  uint8_t program;
  bool sustain;      // pedal down
  float volume;      // CC 7, as gain
  float expression;  // CC 11, as gain
  float pan_l;       // CC 10, as constant-power gains
  float pan_r;
  float bend;        // pitch bend as a frequency ratio
} channel_t;

typedef enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_RELEASE } env_stage_t;

typedef struct {
  env_stage_t stage;
  uint8_t channel;
  uint8_t note;
  bool key_down;     // false once note off arrives, even if the pedal holds it
  bool drum;
  uint32_t started;  // for stealing the oldest voice
  float velocity;    // velocity as gain
  float level;       // envelope

  // Tonal voices
  patch_t const *patch;
  float freq;        // before pitch bend
  float phase;       // 0..1
  float attack_inc;
  float decay_coef;
  float release_coef;
  float lp1, lp2;    // filter state

  // Drums: a sine with falling pitch plus filtered noise, each decaying
  float tone_freq, tone_end, tone_sweep, tone_amp, tone_decay;
  float noise_amp, noise_decay, noise_coef, noise_lp;
  bool noise_highpass;
} voice_t;

static channel_t channels[16];
static voice_t voices[NUM_VOICES];
static uint32_t voice_counter;
static uint32_t noise_state = 0x12345678;

#define SINE_SIZE 256
static float sine_table[SINE_SIZE + 1];

//--------------------------------------------------------------------+
// Helpers
//--------------------------------------------------------------------+

// Per-sample multiplier that decays to -60 dB over the given seconds
static float decay_coef(float seconds) {

  if (seconds <= 0.0f) { return 0.0f; }

  return expf(-6.9f / (seconds * SAMPLE_RATE));

}

static float note_freq(uint8_t note) {

  return 440.0f * powf(2.0f, (note - 69) / 12.0f);

}

static inline float noise(void) {

  // xorshift32
  uint32_t x = noise_state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  noise_state = x;

  return (int32_t)x * (1.0f / 2147483648.0f);

}

static inline float sine(float phase) {

  float pos = phase * SINE_SIZE;
  unsigned i = (unsigned)pos;
  float frac = pos - i;
  i &= SINE_SIZE - 1;

  return sine_table[i] + (sine_table[i + 1] - sine_table[i]) * frac;

}

// PolyBLEP: smooths the jump in a saw or square wave to cut aliasing
static inline float poly_blep(float t, float dt) {

  if (t < dt) {

    t /= dt;
    return t + t - t * t - 1.0f;

  }

  if (t > 1.0f - dt) {

    t = (t - 1.0f) / dt;
    return t * t + t + t + 1.0f;

  }

  return 0.0f;

}

static inline float oscillator(wave_t wave, float t, float dt) {

  switch (wave) {

    case WAVE_SINE:
      return sine(t);

    case WAVE_TRIANGLE:
      return t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;

    case WAVE_SAW:
      return 2.0f * t - 1.0f - poly_blep(t, dt);

    case WAVE_SQUARE: {
      float t2 = t + 0.5f;
      if (t2 >= 1.0f) { t2 -= 1.0f; }
      return (t < 0.5f ? 1.0f : -1.0f) + poly_blep(t, dt) - poly_blep(t2, dt);
    }

    default:
      return noise();

  }

}

// Controller defaults (as for Reset All Controllers); keeps the program
static void channel_defaults(channel_t *ch) {

  *ch = (channel_t){
    .program = ch->program,
    .volume = (100.0f / 127.0f) * (100.0f / 127.0f),
    .expression = 1.0f,
    .pan_l = 0.70710678f,
    .pan_r = 0.70710678f,
    .bend = 1.0f,
  };

}

//--------------------------------------------------------------------+
// Voice allocation
//--------------------------------------------------------------------+

static voice_t *allocate_voice(uint8_t channel, uint8_t note) {

  voice_t *best = NULL;

  // The same note again on the same channel reuses its voice
  for (int i = 0; i < NUM_VOICES; i++) {

    voice_t *v = &voices[i];

    if (v->stage != ENV_OFF && v->channel == channel && v->note == note) { return v; }

  }

  for (int i = 0; i < NUM_VOICES; i++) {

    if (voices[i].stage == ENV_OFF) { return &voices[i]; }

  }

  // All busy: take the quietest released voice, or failing that the oldest
  synth_stats.voices_stolen++;

  for (int i = 0; i < NUM_VOICES; i++) {

    voice_t *v = &voices[i];

    if (v->stage == ENV_RELEASE && (!best || v->level < best->level)) { best = v; }

  }

  if (best) { return best; }

  best = &voices[0];

  for (int i = 1; i < NUM_VOICES; i++) {

    if ((int32_t)(voices[i].started - best->started) < 0) { best = &voices[i]; }

  }

  return best;

}

static void release_voice(voice_t *v) {

  if (v->stage != ENV_OFF && !v->drum) { v->stage = ENV_RELEASE; }

}

static void start_drum(voice_t *v, uint8_t note) {

  // Defaults: a short burst of bright noise
  float tone_amp = 0.0f, tone_freq = 100.0f, tone_end = 100.0f, sweep_time = 0.05f, tone_time = 0.1f;
  float noise_amp = 0.3f, noise_time = 0.1f, cutoff = 4000.0f;
  bool highpass = true;

  switch (note) {

    case 35: case 36: // kick
      tone_amp = 1.2f; tone_freq = 160.0f; tone_end = 48.0f; sweep_time = 0.04f; tone_time = 0.45f;
      noise_amp = 0.3f; noise_time = 0.015f; cutoff = 1500.0f; highpass = false;
      break;

    case 37: // side stick
      tone_amp = 0.4f; tone_freq = 450.0f; tone_end = 400.0f; tone_time = 0.04f;
      noise_amp = 0.4f; noise_time = 0.04f; cutoff = 2000.0f;
      break;

    case 38: case 40: // snare
      tone_amp = 0.5f; tone_freq = 230.0f; tone_end = 180.0f; sweep_time = 0.02f; tone_time = 0.12f;
      noise_amp = 0.8f; noise_time = 0.25f; cutoff = 1200.0f;
      break;

    case 39: // clap
      noise_amp = 0.8f; noise_time = 0.18f; cutoff = 1000.0f;
      break;

    case 41: case 43: case 45: case 47: case 48: case 50: // toms, low to high
      tone_end = 75.0f + (note - 41) * 14.0f; tone_freq = tone_end * 1.6f;
      tone_amp = 0.9f; sweep_time = 0.05f; tone_time = 0.5f;
      noise_amp = 0.2f; noise_time = 0.04f; cutoff = 1500.0f; highpass = false;
      break;

    case 42: // closed hi-hat
      noise_amp = 0.45f; noise_time = 0.06f; cutoff = 7000.0f;
      break;

    case 44: // pedal hi-hat
      noise_amp = 0.35f; noise_time = 0.08f; cutoff = 6000.0f;
      break;

    case 46: // open hi-hat
      noise_amp = 0.45f; noise_time = 0.45f; cutoff = 7000.0f;
      break;

    case 49: case 52: case 57: // crash, china
      noise_amp = 0.55f; noise_time = 1.6f; cutoff = 4000.0f;
      break;

    case 55: // splash
      noise_amp = 0.5f; noise_time = 0.7f; cutoff = 5000.0f;
      break;

    case 51: case 59: // ride
      noise_amp = 0.3f; noise_time = 1.0f; cutoff = 8000.0f;
      tone_amp = 0.15f; tone_freq = tone_end = 3200.0f; tone_time = 0.6f;
      break;

    case 53: // ride bell
      noise_amp = 0.15f; noise_time = 0.6f; cutoff = 6000.0f;
      tone_amp = 0.35f; tone_freq = tone_end = 850.0f; tone_time = 0.7f;
      break;

    case 54: // tambourine
      noise_amp = 0.45f; noise_time = 0.2f; cutoff = 8000.0f;
      break;

    case 56: // cowbell
      tone_amp = 0.45f; tone_freq = tone_end = 560.0f; tone_time = 0.25f;
      noise_amp = 0.0f;
      break;

    default:
      break;

  }

  v->tone_freq = tone_freq;
  v->tone_end = tone_end;
  v->tone_sweep = decay_coef(sweep_time);
  v->tone_amp = tone_amp;
  v->tone_decay = decay_coef(tone_time);
  v->noise_amp = noise_amp;
  v->noise_decay = decay_coef(noise_time);
  v->noise_coef = 1.0f - expf(-2.0f * PI_F * cutoff / SAMPLE_RATE);
  v->noise_lp = 0.0f;
  v->noise_highpass = highpass;
  v->phase = 0.0f;

}

//--------------------------------------------------------------------+
// MIDI handlers
//--------------------------------------------------------------------+

void synth_note_on(uint8_t channel, uint8_t note, uint8_t velocity) {

  // Velocity 0 is the common shorthand for note off
  if (velocity == 0) {

    synth_note_off(channel, note);
    return;

  }

  synth_stats.note_on++;

  float vel = velocity / 127.0f;

  __disable_irq();

  voice_t *v = allocate_voice(channel, note);
  bool retrigger = v->stage != ENV_OFF && v->channel == channel && v->note == note;

  v->channel = channel;
  v->note = note;
  v->key_down = true;
  v->started = voice_counter++;
  v->velocity = 0.15f + 0.85f * vel * vel;
  v->drum = channel == DRUM_CHANNEL;

  if (v->drum) {

    start_drum(v, note);
    v->level = 1.0f;
    v->stage = ENV_DECAY;

  }
  else {

    patch_t const *p = patch_for(channels[channel].program);

    v->patch = p;
    v->freq = note_freq(note);
    v->attack_inc = p->attack > 0.0f ? 1.0f / (p->attack * SAMPLE_RATE) : 1.0f;
    v->decay_coef = decay_coef(p->decay);
    v->release_coef = decay_coef(p->release);

    if (!retrigger) {

      v->phase = 0.0f;
      v->level = 0.0f;
      v->lp1 = v->lp2 = 0.0f;

    }

    v->stage = ENV_ATTACK;

  }

  __enable_irq();

}

void synth_note_off(uint8_t channel, uint8_t note) {

  synth_stats.note_off++;

  __disable_irq();

  for (int i = 0; i < NUM_VOICES; i++) {

    voice_t *v = &voices[i];

    if (v->stage != ENV_OFF && v->key_down && v->channel == channel && v->note == note) {

      v->key_down = false;
      if (!channels[channel].sustain) { release_voice(v); }

    }

  }

  __enable_irq();

}

void synth_control_change(uint8_t channel, uint8_t controller, uint8_t value) {

  synth_stats.control_change++;

  channel_t *ch = &channels[channel];
  float x = value / 127.0f;

  __disable_irq();

  switch (controller) {

    case 7: // volume
      ch->volume = x * x;
      break;

    case 10: { // pan
      float angle = x * (PI_F / 2.0f);
      ch->pan_l = cosf(angle);
      ch->pan_r = sinf(angle);
      break;
    }

    case 11: // expression
      ch->expression = x * x;
      break;

    case 64: // sustain pedal
      ch->sustain = value >= 64;
      if (!ch->sustain) {
        for (int i = 0; i < NUM_VOICES; i++) {
          if (voices[i].channel == channel && !voices[i].key_down) { release_voice(&voices[i]); }
        }
      }
      break;

    case 120: // all sound off
      for (int i = 0; i < NUM_VOICES; i++) {
        if (voices[i].channel == channel) { voices[i].stage = ENV_OFF; }
      }
      break;

    case 121: // reset all controllers
      channel_defaults(ch);
      break;

    case 123: // all notes off
      for (int i = 0; i < NUM_VOICES; i++) {
        if (voices[i].channel == channel) {
          voices[i].key_down = false;
          release_voice(&voices[i]);
        }
      }
      break;

    default: // reverb/chorus depth, modulation, bank select etc. ignored
      break;

  }

  __enable_irq();

}

void synth_program_change(uint8_t channel, uint8_t program) {

  synth_stats.program_change++;

  channels[channel].program = program;

}

void synth_pitch_bend(uint8_t channel, int16_t bend) {

  synth_stats.pitch_bend++;

  // The General MIDI default range of +/- 2 semitones
  channels[channel].bend = powf(2.0f, (bend / 8192.0f) * 2.0f / 12.0f);

}

void synth_init(void) {

  for (int i = 0; i <= SINE_SIZE; i++) {

    sine_table[i] = sinf(2.0f * PI_F * i / SINE_SIZE);

  }

  synth_reset();

}

void synth_reset(void) {

  __disable_irq();

  for (int i = 0; i < NUM_VOICES; i++) { voices[i].stage = ENV_OFF; }
  for (int c = 0; c < 16; c++) { channels[c].program = 0; channel_defaults(&channels[c]); }

  __enable_irq();

}

bool synth_active(void) {

  for (int i = 0; i < NUM_VOICES; i++) {

    if (voices[i].stage != ENV_OFF) { return true; }

  }

  return false;

}

//--------------------------------------------------------------------+
// Rendering
//--------------------------------------------------------------------+

static void render_tonal(voice_t *v, float *mix_l, float *mix_r, unsigned frames) {

  channel_t const *ch = &channels[v->channel];
  patch_t const *p = v->patch;

  float gain = v->velocity * ch->volume * ch->expression * p->gain;
  float gain_l = gain * ch->pan_l;
  float gain_r = gain * ch->pan_r;

  float dt = v->freq * ch->bend / SAMPLE_RATE;
  if (dt > 0.45f) { dt = 0.45f; }

  // The filter opens with the envelope; updated once per block (2 ms)
  float cutoff = p->cutoff + p->cutoff_env * v->level;
  if (cutoff > 0.4f * SAMPLE_RATE) { cutoff = 0.4f * SAMPLE_RATE; }
  float a = 1.0f - expf(-2.0f * PI_F * cutoff / SAMPLE_RATE);

  float phase = v->phase, level = v->level, lp1 = v->lp1, lp2 = v->lp2;
  env_stage_t stage = v->stage;

  for (unsigned i = 0; i < frames; i++) {

    switch (stage) {

      case ENV_ATTACK:
        level += v->attack_inc;
        if (level >= 1.0f) { level = 1.0f; stage = ENV_DECAY; }
        break;

      case ENV_DECAY:
        level = p->sustain + (level - p->sustain) * v->decay_coef;
        if (p->sustain == 0.0f && level < SILENT) { stage = ENV_OFF; }
        break;

      case ENV_RELEASE:
        level *= v->release_coef;
        if (level < SILENT) { stage = ENV_OFF; }
        break;

      default:
        level = 0.0f;
        break;

    }

    if (stage == ENV_OFF) { break; }

    float s = oscillator(p->wave, phase, dt);
    phase += dt;
    if (phase >= 1.0f) { phase -= 1.0f; }

    lp1 += a * (s - lp1);
    lp2 += a * (lp1 - lp2);

    s = lp2 * level;
    mix_l[i] += s * gain_l;
    mix_r[i] += s * gain_r;

  }

  v->phase = phase;
  v->level = level;
  v->lp1 = lp1;
  v->lp2 = lp2;
  v->stage = stage;

}

static void render_drum(voice_t *v, float *mix_l, float *mix_r, unsigned frames) {

  channel_t const *ch = &channels[v->channel];

  float gain = v->velocity * ch->volume * ch->expression;
  float gain_l = gain * ch->pan_l;
  float gain_r = gain * ch->pan_r;

  float freq = v->tone_freq, phase = v->phase, tone_amp = v->tone_amp;
  float noise_amp = v->noise_amp, lp = v->noise_lp;

  for (unsigned i = 0; i < frames; i++) {

    float s = 0.0f;

    if (tone_amp > SILENT) {

      s += sine(phase) * tone_amp;
      phase += freq / SAMPLE_RATE;
      if (phase >= 1.0f) { phase -= 1.0f; }
      freq = v->tone_end + (freq - v->tone_end) * v->tone_sweep;
      tone_amp *= v->tone_decay;

    }

    if (noise_amp > SILENT) {

      float n = noise();
      lp += v->noise_coef * (n - lp);
      s += (v->noise_highpass ? n - lp : lp) * noise_amp;
      noise_amp *= v->noise_decay;

    }

    mix_l[i] += s * gain_l;
    mix_r[i] += s * gain_r;

  }

  v->tone_freq = freq;
  v->phase = phase;
  v->tone_amp = tone_amp;
  v->noise_amp = noise_amp;
  v->noise_lp = lp;

  if (tone_amp <= SILENT && noise_amp <= SILENT) { v->stage = ENV_OFF; }

}

// Loudest mix level seen, before the limiter (1.0 is full scale);
// readable from gdb, and writable to reset it
volatile float synth_peak;

// Limiter: linear up to the knee, then curves smoothly towards full scale
// (a tanh-shaped shoulder) instead of clipping hard
#define KNEE 0.6f

static inline float soft_clip(float x) {

  float a = fabsf(x);

  if (a <= KNEE) { return x; }

  float t = (a - KNEE) * (1.0f / (1.0f - KNEE));
  float shoulder = t >= 3.0f ? 1.0f : t * (27.0f + t * t) / (27.0f + 9.0f * t * t);
  float y = KNEE + (1.0f - KNEE) * shoulder;

  return x < 0.0f ? -y : y;

}

void synth_render(uint32_t *out, unsigned frames) {

  float mix_l[AUDIO_BLOCK] = { 0 };
  float mix_r[AUDIO_BLOCK] = { 0 };

  if (frames > AUDIO_BLOCK) { frames = AUDIO_BLOCK; }

  for (int i = 0; i < NUM_VOICES; i++) {

    voice_t *v = &voices[i];

    if (v->stage == ENV_OFF) { continue; }

    if (v->drum) { render_drum(v, mix_l, mix_r, frames); }
    else         { render_tonal(v, mix_l, mix_r, frames); }

  }

  float peak = synth_peak;

  for (unsigned i = 0; i < frames; i++) {

    float yl = mix_l[i] * MASTER_GAIN;
    float yr = mix_r[i] * MASTER_GAIN;

    peak = fmaxf(peak, fmaxf(fabsf(yl), fabsf(yr)));

    int32_t l = 2048 + (int32_t)(soft_clip(yl) * DAC_SWING);
    int32_t r = 2048 + (int32_t)(soft_clip(yr) * DAC_SWING);

    out[i] = ((uint32_t)r << 16) | (uint32_t)l;

  }

  synth_peak = peak;

}
