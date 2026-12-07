#ifndef WHEELS_H
#define WHEELS_H

/* More racing wheels (besides the T598, which has its own code in usb_controllers.c).
 *
 * Two parts:
 *  1. Wheel inspector: a wheel OmniPad doesn't support yet is NOT taken over. Its USB
 *     descriptors are written to the log once and a notification asks the user to share
 *     the log, so support can be added without owning the wheel.
 *  2. Supported wheels (experimental): the input layout is read from the wheel's own HID
 *     report descriptor (no guessed byte offsets), steering -> left stick, pedals -> L2/R2,
 *     buttons per wheel profile. Logitech wheels get a centering spring through the
 *     classic Logitech force feedback protocol (as in Linux hid-lg4ff).
 *
 * Build with -DWHEELS_ENABLE=0 to leave all of this out (the payload is then byte for
 * byte the same as before this was added). */

#ifndef WHEELS_ENABLE
#define WHEELS_ENABLE 1
#endif

#include "pad_types.h"
#include <stdint.h>
#include <stddef.h>

#if WHEELS_ENABLE

/* Logitech centering spring strength in percent (0 = no force feedback) */
#ifndef WHEEL_LG_SPRING_PCT
#define WHEEL_LG_SPRING_PCT 30
#endif
/* Logitech rotation range to set, degrees (0 = leave the wheel's own setting) */
#ifndef WHEEL_LG_RANGE_DEG
#define WHEEL_LG_RANGE_DEG 0
#endif
/* Seconds after connecting during which every changed input report is logged in full
 * (to check the button/pedal mapping from a tester's log). 0 = off */
#ifndef WHEEL_RAW_LOG_SEC
#define WHEEL_RAW_LOG_SEC 120
#endif

typedef enum {
    WHEEL_FFB_NONE = 0,
    WHEEL_FFB_LOGITECH          /* classic Logitech 7-byte output commands */
} wheel_ffb_t;

#define WHEEL_AXIS_NONE 0xff
/* Axis index = HID Generic Desktop usage - 0x30: 0 X, 1 Y, 2 Z, 3 Rx, 4 Ry, 5 Rz, 6 Slider, 7 Dial */
#define WHEEL_AXES 8
#define WHEEL_BUTTONS 32

typedef struct {
    uint16_t    vid, pid;
    const char *name;
    int         supported;     /* 1 = taken over (experimental), 0 = inspector only */
    const char *hint;          /* shown when inspector-only, may be NULL */
    uint8_t     gas_axis, brake_axis, clutch_axis;
    uint32_t    buttons[WHEEL_BUTTONS]; /* HID button n+1 -> PAD_* mask */
    wheel_ffb_t ffb;
    int         lg_native_switch; /* 1 = Logitech wheel in compatibility mode: send the
                                   * "switch to native mode" command, it then reconnects */
} wheel_profile_t;

/* A known wheel, or NULL. Only checked for devices nothing else claimed. */
const wheel_profile_t *wheel_find(uint16_t vid, uint16_t pid);
/* Same, but also tells apart wheels that share a product ID by their bcdDevice
 * (Logitech G25/G27/DFGT/G29 all start as 046d:c294 in compatibility mode). */
const wheel_profile_t *wheel_find_dev(uint16_t vid, uint16_t pid, uint16_t bcd_device);
/* The "switch to native mode" command for a profile with lg_native_switch: 7, or 0 if none */
int wheel_lg_native_packet(const wheel_profile_t *p, uint8_t out[7]);
/* Any device from a wheel maker's wheel range (for the inspector), including unknown models */
int wheel_is_candidate(uint16_t vid, uint16_t pid);

/* ---- HID report descriptor -> input layout ---- */
typedef struct {
    uint8_t  present;
    uint16_t bit;              /* bit offset after the report ID byte */
    uint8_t  size;             /* bits */
    int32_t  lmin, lmax;
} wheel_field_t;

typedef struct {
    int           ok;
    uint8_t       report_id;   /* 0 = the device uses no report IDs */
    uint16_t      report_bits;
    wheel_field_t axis[WHEEL_AXES];
    wheel_field_t hat;
    wheel_field_t button[WHEEL_BUTTONS];
    int           button_count;
} wheel_layout_t;

/* Parse a HID report descriptor; picks the input report that holds the X axis. */
int wheel_parse_report_desc(const uint8_t *d, size_t n, wheel_layout_t *out);

/* Per-wheel running state (pedal rest direction, steering hysteresis) */
typedef struct {
    int pedal_seen[WHEEL_AXES];
    int pedal_inverted[WHEEL_AXES];  /* 1 = released at logical max */
    int steer_active;
} wheel_state_t;

/* Fill a controller state from one input report. Returns 1 if the report was the wheel's. */
int wheel_parse_input(const wheel_profile_t *p, const wheel_layout_t *l, wheel_state_t *s,
                      const uint8_t *data, size_t len, pad_state_t *st);

/* Read one field from a report body (after the report ID). Exposed for tests. */
int32_t wheel_field_value(const wheel_field_t *f, const uint8_t *body, size_t body_len);

/* ---- Logitech force feedback packets (7 bytes, from Linux hid-lg4ff) ----
 * Fill out[7] with packet `step` of the start / stop sequence; return 7, -1 to skip, 0 when done. */
int wheel_lg_start_packet(int step, uint8_t out[7]);
int wheel_lg_stop_packet(int step, uint8_t out[7]);
/* Autocenter spring packets for magnitude 0..0xffff (step 0: strength, step 1: enable) */
void wheel_lg_autocenter(uint16_t magnitude, int step, uint8_t out[7]);

#endif /* WHEELS_ENABLE */
#endif /* WHEELS_H */
