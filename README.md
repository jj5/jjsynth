# jjsynth

A USB midi synth. This is my solution for the [Crustacean Chirpy Chip Challenge](https://pulham.info/cccc.html).

jjsynth is firmware for a WeAct STM32G431CBU6 core board. Plug it into a computer and it shows up as a
class-compliant USB MIDI device called "jjsynth" (no driver needed). It plays the MIDI it receives through a
24-voice General MIDI style synthesiser, with synthesised drums, and outputs stereo audio from the chip's own DAC.

```bash
bin/setup.sh    # install the toolchain (once)
bin/flash.sh    # build and flash over the ST-Link
bin/play.sh     # play midi/eye-of-the-tiger.mid on the synth
```

I made some notes over here: https://www.jj5.net/wiki/Crustacean_Chirpy_Chip_Challenge

## Shopping list

This is the hardware that we use:

- [WeAct STM32G431CB](https://www.aliexpress.com/item/1005011867512663.html)
- [WeAct Mini Debugger STLink V2.1](https://www.aliexpress.com/item/1005005303809188.html)
- [XH-M802 Stereo Tone Board](https://www.aliexpress.com/item/1005013713566739.html)
- [XH-A157 PAM8403 Stereo Audio Amplifier](https://www.aliexpress.com/item/1005011851498125.html)
- [3.5mm Male 3P cable](https://www.aliexpress.com/item/1005005309889470.html)
- [8ohm 3W 2.0 Terminal Speaker](https://www.aliexpress.com/item/1005008267342362.html) x2
- 0.47 uF capacitors for DC blocking x2
- USB-C cable x2

## Hardware

| Part                         | Connection                                                                 |
| ---------------------------- | -------------------------------------------------------------------------- |
| WeAct STM32G431CB            | USB-C to the computer (power and MIDI)                                     |
| ST-Link/V2.1 "Mini Debugger" | SWDIO, SWCLK, GND to the board's SWD header (flashing and debugging)       |
| Left audio                   | PA4 (labelled A4), through a 0.47 µF DC blocking capacitor, yellow wire    |
| Right audio                  | PA5 (labelled A5), through a 0.47 µF DC blocking capacitor, red wire       |
| XH-M802 tone board           | Between the DAC and the amp (bass, treble, volume)                         |
| XH-A157 amplifier (PAM8406)  | Powered from its own 5 V supply, ground shared with the board              |
| LED                          | PC6, on the board                                                          |
| KEY button                   | PC13, on the board                                                         |

The LED blinks at 1 Hz until the computer has set up the USB device, then lights while any note is sounding.
Holding KEY plays a test A440 on the left channel only, which checks the audio path without a computer.

### DC blocking capacitors

```
PA4 (A4) ──┤├── 0.47 µF ── yellow ──▶ tone board L in
PA5 (A5) ──┤├── 0.47 µF ── red ─────▶ tone board R in
G ───────────────────────── black ──▶ tone board ground
```

The DAC can't output negative voltages, so the audio swings up and down around mid-scale: code 2048, about
1.65 V. Silence is a steady 1.65 V. A capacitor in series with each channel blocks that constant (DC) voltage
and passes only the changes, which are the sound, so the tone board and amp get audio centred on 0 V as they
expect. Without them the 1.65 V would be fed into the tone board's volume control and the amp's input, which
can cause scratchy pots, a thump at power-on and an off-centre signal that distorts sooner.

A ceramic or film capacitor is best, as they don't care which way round they go. If you use an electrolytic,
put its + leg towards the STM32, the side with the 1.65 V.

The capacitor and the input it feeds form a high-pass filter that rolls off the lowest notes below
f = 1 / (2π × R × C), where R is the input's resistance. With 0.47 µF, an input of 10 kΩ or more puts that
below about 34 Hz, under the lowest notes in the test song. A larger capacitor, such as 1 µF, moves the
corner lower still.

## Repository layout

| Path                         | Contents                                                                   |
| ---------------------------- | -------------------------------------------------------------------------- |
| `bin/`                       | Scripts: setup, build, flash, debug, play                                  |
| `firmware/CMakeLists.txt`    | The build                                                                  |
| `firmware/cmake/`            | The CMake toolchain file for arm-none-eabi-gcc                             |
| `firmware/STM32G431xB_FLASH.ld` | Linker script: 128 KB flash, 32 KB RAM                                  |
| `firmware/src/`              | The firmware                                                               |
| `lib/`                       | Libraries, as git submodules                                               |
| `midi/`                      | Test songs, not included in repo                                           |

The firmware source files:

| File                  | Purpose                                                                         |
| --------------------- | ------------------------------------------------------------------------------- |
| `main.c`              | Start-up, the main loop, the LED and the KEY button                             |
| `board.h`             | Which pins the LED and button are on                                            |
| `clock.c`             | System clock setup (170 MHz) and the millisecond tick                           |
| `usb.c`               | USB clock setup, USB interrupt handlers, TinyUSB start-up                       |
| `usb_descriptors.c`   | What the device tells the host about itself: IDs, names, the MIDI interface     |
| `tusb_config.h`       | TinyUSB build options                                                           |
| `midi.c`              | Reads MIDI packets from USB and passes them to the synth                        |
| `synth.c`             | The synthesiser: voices, patches, drums, mixing                                 |
| `audio.c`             | The DAC, timer and DMA that play the synth's output                             |

## Libraries

All three are git submodules under `lib/`, pinned to a release. `bin/build.sh` fetches them if they're missing.

- **CMSIS 6** (`lib/CMSIS_6`, from ARM): the Cortex-M4 core support. It defines the core's own registers
  (NVIC, SysTick, the DWT cycle counter, the FPU) and the functions for using them, such as `NVIC_EnableIRQ()`,
  `NVIC_SetPriority()`, `SysTick_Config()`, `__disable_irq()` and `__enable_irq()`.
- **cmsis-device-g4** (`lib/cmsis-device-g4`, from ST): the STM32G4 chip support. `stm32g431xx.h` gives every
  peripheral register a name (`RCC->AHB1ENR`, `DAC1->DHR12RD`, `TIM6->ARR` and so on). It also supplies the
  startup file, which holds the interrupt vector table and the reset handler (copy initialised data to RAM,
  zero the BSS, call `main()`), and `system_stm32g4xx.c`, which turns on the FPU before `main()` runs.
  ST's HAL and LL drivers aren't used: the firmware writes the registers directly.
- **TinyUSB** (`lib/tinyusb`): the USB device stack. Its `stm32_fsdev` driver runs the G4's USB peripheral,
  and its MIDI class driver handles enumeration and turns USB transfers into 4-byte MIDI packets.
  The firmware supplies the configuration (`tusb_config.h`), the descriptors (`usb_descriptors.c`) and a
  millisecond clock (`tusb_time_millis_api()`). It runs without an RTOS.

The C library is newlib-nano, plus libm for `sinf`, `cosf`, `expf` and similar.

## STM32G4 facilities used

The STM32G431 is an ARM Cortex-M4F running at up to 170 MHz, with 128 KB of flash and 32 KB of RAM.

- **Clocks (RCC, PWR, FLASH):** the board's 8 MHz crystal (HSE) feeds the PLL (÷2 × 85 ÷ 2) to give
  170 MHz. Running at 170 MHz needs the regulator in boost mode and 4 flash wait states, with the flash
  prefetch and caches on. The clock setup keeps `FLASH_ACR.DBG_SWEN` set: clearing it locks the debugger out.
- **FPU:** single-precision floating point in hardware. The synth does all its maths in `float`, compiled
  with `-mfpu=fpv4-sp-d16 -mfloat-abi=hard`.
- **SysTick:** the core timer, interrupting every millisecond to advance the tick count behind `clock_ms()`.
- **DWT cycle counter:** counts CPU cycles; used to measure how long each audio block takes to render.
- **USB full-speed device** on PA11/PA12, clocked by the internal 48 MHz oscillator (HSI48). USB needs a
  precise 48 MHz, so the **clock recovery system (CRS)** trims HSI48 against the 1 kHz start-of-frame packets
  the host sends.
- **DAC1:** a 12-bit digital-to-analog converter with two channels: channel 1 on PA4 (left), channel 2 on PA5
  (right), with output buffers on so they can drive the next stage. Above 160 MHz the DAC needs its
  high-frequency mode (`DAC_MCR.HFSEL`).
- **TIM6:** a basic timer that counts 5313 cycles of 170 MHz, about 32,000 times per second. Each time it
  rolls over it sends a trigger (TRGO) that makes both DAC channels output their next sample at the same moment.
- **DMA1 and DMAMUX:** move samples from RAM to the DAC without the CPU (see below). DMAMUX connects the DAC's
  request signal to DMA1 channel 1.
- **GPIO:** PC6 for the LED; PC13 for the KEY button, with the internal pull-down turned on so the pin
  doesn't float when the button is released. A floating input picks up mains hum and reads as false presses.
- **NVIC:** the interrupt controller, which decides which interrupt runs first (see below).
- **Unique device ID:** the 96-bit factory ID becomes the USB serial number.

## How it works

```
 computer                 STM32G431
 ─────────               ─────────────────────────────────────────────────────────────────────
 aplaymidi ──USB──▶ USB peripheral ──IRQ──▶ TinyUSB ──▶ midi_task() ──▶ synth note/controller
                                                         (main loop)       state (voices)
                                                                                 │
                           TIM6 ──32 kHz trigger──▶ DAC1 ◀──DMA── buffer ◀── synth_render()
                                                      │                     (DMA interrupt)
                                                 PA4 / PA5 ──▶ 0.47 µF ──▶ tone board ──▶ amp ──▶ speakers
```

### Start-up

`main()` sets things up in order: `clock_init()` (170 MHz and the 1 ms tick), the LED and button pins,
`synth_init()` (silent voices, default patches), `audio_init()` (DAC, DMA and timer; from here on silence is
being played) and `usb_init()` (the USB clock and TinyUSB). Then it enters the main loop and never returns.

### The main loop and tasks

The main loop calls four tasks in turn, forever:

```c
for (;;) {
  tud_task();   // TinyUSB: handle USB events
  midi_task();  // pass received MIDI to the synth
  key_task();   // the KEY button
  led_task();   // the LED
}
```

This is cooperative multitasking without an operating system. Each task does whatever work is waiting and
returns straight away: it never waits or sleeps. If there's nothing to do it returns immediately, so the loop
goes round millions of times a second and every task is checked very often. A task that blocked would hold
up all the others, so anything slow is either split into small steps or moved into an interrupt.

- `tud_task()` is TinyUSB's worker. The USB interrupt only records what happened (a reset, a setup request,
  a finished transfer) in a queue; `tud_task()` processes the queue: it answers the host's enumeration
  requests and moves received MIDI data into the MIDI driver's receive buffer.
- `midi_task()` reads every complete 4-byte USB MIDI packet waiting in that buffer and calls the synth:
  note on, note off, control change, program change or pitch bend. Other messages are ignored.
- `key_task()` needs to run only every 10 ms. It compares the current time to the time it's next due and
  returns if it's too early. Sampling every 10 ms also debounces the button.
- `led_task()` shows the USB and synth state on the LED.

Tasks that need timing use `clock_ms()`, the millisecond count kept by the SysTick interrupt.

### DMA

DMA (direct memory access) is hardware that copies data between memory and peripherals while the CPU does
something else. jjsynth uses it to feed the DAC 32,000 stereo samples a second without the CPU touching any
of them.

The audio buffer in RAM holds 128 stereo frames. Each frame is one 32-bit word: the left sample in the low 12
bits and the right sample in bits 16–27, which is the layout the DAC's `DHR12RD` register takes for both
channels at once.

1. TIM6 triggers the DAC. The DAC outputs the sample it's holding on both pins and asks the DMA for the next.
2. DMA1 channel 1 copies the next word from the buffer to `DAC1->DHR12RD` and moves on to the next word.
3. The DMA channel is circular: after the last word it goes back to the first and carries on.

The buffer is used as two halves (double buffering). The DMA interrupts when it reaches the middle of the
buffer and again at the end. At the middle, the first half has just been played and the second half is
playing, so the interrupt handler calls `synth_render()` to refill the first half; at the end, it refills
the second half. Each half is 64 frames, 2 ms of audio, so the synth has 2 ms to render each block before
the DMA comes back round to it. Playing Eye of the Tiger takes at most about 55% of that time.

### Interrupts

An interrupt is the hardware stopping the main loop to run a handler function straight away, then carrying
on where it left off. The startup file's vector table says which handler goes with which interrupt. On the
Cortex-M a lower priority number is more urgent, and a more urgent interrupt can interrupt a less urgent one.

| Interrupt           | Priority | Handler                               | Does                                            |
| ------------------- | -------- | ------------------------------------- | ----------------------------------------------- |
| USB_HP, USB_LP      | 0        | `usb.c`: `tud_int_handler()`          | Records USB events for `tud_task()`             |
| DMA1_Channel1       | 2        | `audio.c`: `DMA1_Channel1_IRQHandler` | Renders the next 2 ms of audio                  |
| SysTick             | 15       | `clock.c`: `SysTick_Handler`          | Adds one to the millisecond count               |

USB has the highest priority because its handler is short and the host expects quick responses; rendering
audio can take over a millisecond and mustn't hold USB up. Audio comes next because a late render can be
heard as a click. The SysTick handler does almost nothing, so it can wait. Rendering can be longer than 1 ms,
so a tick can arrive late, but none is lost.

Because rendering runs in an interrupt, it can start in the middle of a MIDI handler that runs in the main
loop. If a handler were halfway through changing a voice when that happened, the renderer would read a
half-changed voice. So the synth handlers that change voices do it with interrupts briefly turned off
(`__disable_irq()` … `__enable_irq()`), which makes each change happen all at once as far as the renderer
can tell. The time with interrupts off is tiny compared with the 2 ms the DMA buffer covers, so no audio
is lost.

### The synthesiser

`synth.c` has 24 voices. A note on takes a voice: first one already playing the same note on the same
channel, then a free one, then the quietest voice that's fading out, then the oldest. Each voice is:

- **an oscillator:** saw or square (band-limited with PolyBLEP so high notes don't alias), triangle, sine
  (from a table) or noise;
- **a two-pole lowpass filter** whose cutoff follows the envelope, so notes start bright and mellow as they
  fade;
- **an envelope:** linear attack, then exponential decay to the sustain level and exponential release.

Each MIDI program (instrument) number picks a patch, a set of the settings above. There's one patch per
General MIDI family (piano, organ, guitar, bass, strings, brass and so on), plus separate patches for the
guitar programs Eye of the Tiger uses (28, 29 and 30). Channel 10 is drums: each drum is a sine swept down
in pitch plus filtered noise, mixed and shaped differently for each drum note (a kick is mostly sine, a
hi-hat is all noise).

It responds to channel volume (CC 7), pan (CC 10), expression (CC 11), the sustain pedal (CC 64),
all sound off (CC 120), reset all controllers (CC 121), all notes off (CC 123) and pitch bend (±2 semitones).

The voices are mixed in stereo, scaled, and passed through a soft limiter that leaves quiet passages alone
and rounds off loud peaks instead of clipping them. The result is converted to 12-bit DAC values centred on
2048 (mid-scale) and kept clear of the rails, which the DAC's output buffers can't quite reach.

### Debugging

`bin/debug.sh` flashes the board and starts gdb attached through OpenOCD. Some variables are there to be
read from the debugger:

- `synth_stats`: counts of each kind of MIDI message received, and of voices stolen;
- `synth_peak`: the loudest mix level before the limiter;
- `audio_load_max`: the most CPU time a render has taken, in tenths of a percent of the time available.

## udev rules for libvirt USB integration

In the following replace 'myvm' with the name of the VM. In my environment the VM is 'proviso'.

### udev rule for jj5 jjsynth

When the board appears on the host, a udev rule tells libvirt to attach it to the VM. This works without the viewer window open, doesn't use SPICE redirection channels, and reattaches the board every time it resets or is reflashed.

1. Find the VM's name (I'll call it myvm below; use yours):

```bash
virsh -c qemu:///system list --all
```

2. Create /etc/libvirt/jjsynth-usb.xml:

```xml
<hostdev mode='subsystem' type='usb' managed='yes'>
  <source>
    <vendor id='0x1209'/>
    <product id='0x0001'/>
  </source>
</hostdev>
```

3. Create /etc/udev/rules.d/90-jjsynth-vm.rules (keep each rule on one line):

```udev
ACTION=="add", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="1209", ATTR{idProduct}=="0001", RUN+="/usr/bin/virsh -c qemu:///system attach-device myvm /etc/libvirt/jjsynth-usb.xml --live"
ACTION=="remove", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ENV{PRODUCT}=="1209/1/*", RUN+="/usr/bin/virsh -c qemu:///system detach-device myvm /etc/libvirt/jjsynth-usb.xml --live"
```

The remove rule tidies up when the board disconnects. If libvirt has already removed the device by itself, the command just fails, which does no harm.

4. Reload the rules, then unplug the board and plug it back in:

```bash
sudo udevadm control --reload
```

### udev rule for STLink debugger

For the ST-Link you need two more files on the host, in the same pattern as the board's: one that tells libvirt which device to attach, and one udev rule file. Replace myvm with your VM's name.

1. /etc/libvirt/stlink-usb.xml

```xml
<hostdev mode='subsystem' type='usb' managed='yes'>
  <source>
    <vendor id='0x0483'/>
    <product id='0x3752'/>
  </source>
</hostdev>
```

2. /etc/udev/rules.d/90-stlink-vm.rules (keep each rule on one line)

```udev
ACTION=="add", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="0483", ATTR{idProduct}=="3752", RUN+="/usr/bin/virsh -c qemu:///system attach-device myvm /etc/libvirt/stlink-usb.xml --live"
ACTION=="remove", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ENV{PRODUCT}=="483/3752/*", RUN+="/usr/bin/virsh -c qemu:///system detach-device myvm /etc/libvirt/stlink-usb.xml --live"
```

In the remove rule, the vendor is written 483, not 0483, because udev's PRODUCT field drops leading zeros.

3. Activate it:

In the SPICE viewer, untick the ST-Link under File → USB device selection, so SPICE and libvirt don't both try to claim it.

```bash
sudo udevadm control --reload.
```

Unplug the ST-Link and plug it back in.
Inside the VM, lsusb should then show 0483:3752 STMicroelectronics ST-LINK/V2.1.