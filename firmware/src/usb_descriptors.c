// USB descriptors: a class-compliant USB MIDI device named "jjsynth"

#include <string.h>

#include "stm32g4xx.h"
#include "tusb.h"

// pid.codes test VID/PID, fine for personal use; an open source project can
// get its own free PID from pid.codes
#define USB_VID 0x1209
#define USB_PID 0x0001

enum {
  STRID_LANGID = 0,
  STRID_MANUFACTURER,
  STRID_PRODUCT,
  STRID_SERIAL,
};

static tusb_desc_device_t const desc_device = {
  .bLength            = sizeof(tusb_desc_device_t),
  .bDescriptorType    = TUSB_DESC_DEVICE,
  .bcdUSB             = 0x0200,
  .bDeviceClass       = 0x00,
  .bDeviceSubClass    = 0x00,
  .bDeviceProtocol    = 0x00,
  .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
  .idVendor           = USB_VID,
  .idProduct          = USB_PID,
  .bcdDevice          = 0x0100,
  .iManufacturer      = STRID_MANUFACTURER,
  .iProduct           = STRID_PRODUCT,
  .iSerialNumber      = STRID_SERIAL,
  .bNumConfigurations = 1,
};

uint8_t const *tud_descriptor_device_cb(void) {

  return (uint8_t const *)&desc_device;

}

enum {
  ITF_NUM_MIDI = 0,
  ITF_NUM_MIDI_STREAMING,
  ITF_NUM_TOTAL
};

#define EPNUM_MIDI_OUT 0x01
#define EPNUM_MIDI_IN  0x81

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN)

static uint8_t const desc_configuration[] = {
  // Config number, interface count, string index, total length, attributes, power in mA
  TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 500),
  // Interface number, string index, EP out & EP in address, EP size
  TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 0, EPNUM_MIDI_OUT, EPNUM_MIDI_IN, 64),
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {

  (void)index;

  return desc_configuration;

}

static char const *const strings[] = {
  [STRID_MANUFACTURER] = "jj5",
  [STRID_PRODUCT]      = "jjsynth",
};

static uint16_t desc_str[32 + 1];

// Serial number: the chip's 96-bit unique ID as 24 hex digits
static size_t serial_string(uint16_t *out) {

  static char const hex[] = "0123456789ABCDEF";
  uint8_t const *uid = (uint8_t const *)UID_BASE;

  for (size_t i = 0; i < 12; i++) {

    out[i * 2]     = hex[uid[i] >> 4];
    out[i * 2 + 1] = hex[uid[i] & 0xf];

  }

  return 24;

}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {

  (void)langid;

  size_t count;

  if (index == STRID_LANGID) {

    desc_str[1] = 0x0409; // English (US)
    count = 1;

  }
  else if (index == STRID_SERIAL) {

    count = serial_string(&desc_str[1]);

  }
  else if (index < TU_ARRAY_SIZE(strings) && strings[index]) {

    char const *str = strings[index];
    count = strlen(str);
    if (count > 32) { count = 32; }
    for (size_t i = 0; i < count; i++) { desc_str[1 + i] = (uint8_t)str[i]; }

  }
  else {

    return NULL;

  }

  // First byte is the total length in bytes, second is the descriptor type
  desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * count + 2));

  return desc_str;

}
