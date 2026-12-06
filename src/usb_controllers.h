#ifndef USB_CONTROLLERS_H
#define USB_CONTROLLERS_H

#include "pad_types.h"
#include <stdint.h>
#include <stddef.h>

typedef enum {
    CTRL_UNKNOWN = 0,
    CTRL_NINTENDO_SWITCH_PRO,
    CTRL_SONY_DS4,
    CTRL_SONY_DS3,
    CTRL_XBOX_XINPUT,
    CTRL_8BITDO_ADAPTER,
    CTRL_GENERIC_HID,
    CTRL_THRUSTMASTER_T598,
    CTRL_MAYFLASH_BAR,      /* Mayflash DolphinBar in a mouse mode: Wii Remote as a light gun (lightgun.h) */
    CTRL_WHEEL              /* other racing wheels, layout from their HID descriptor (wheels.h) */
} usb_controller_type_t;

/* T598 steering sensitivity in percent. 100 = full wheel lock gives full stick.
 * 300 = full stick is reached at one third of the wheel's rotation. */
#ifndef T598_STEER_GAIN_PCT
#define T598_STEER_GAIN_PCT 100
#endif

/* Games ignore small stick movements near center. As soon as the wheel leaves
 * center, the stick output jumps to this percent so small turns still steer. */
#ifndef T598_STEER_ANTIDEADZONE_PCT
#define T598_STEER_ANTIDEADZONE_PCT 20 /* tuned on hardware with force feedback on (was 40 without) */
#endif

/* Wheel movement (raw units out of 65536) treated as "centered", to avoid jitter.
 * About 61 units per degree at 1080 degrees; the wheel rests ~84 off center.
 * Steering turns on past this value and off again below half of it. */
#ifndef T598_STEER_CENTER_DZ
#define T598_STEER_CENTER_DZ 240 /* ~4 degrees; was 96 before force feedback */
#endif

/* T598 force feedback: a centering spring sent to the wheel's motor.
 * Set T598_FFB_ENABLE to 0 to build without any force feedback.
 * SPRING_PCT = how fast the pull grows as you turn away from center.
 * MAX_PCT    = cap on the pull, the safety limit (percent of the spring maximum).
 * GAIN_PCT   = overall wheel force gain. */
#ifndef T598_FFB_ENABLE
#define T598_FFB_ENABLE 1
#endif
#ifndef T598_FFB_SPRING_PCT
#define T598_FFB_SPRING_PCT 25
#endif
#ifndef T598_FFB_MAX_PCT
#define T598_FFB_MAX_PCT 40
#endif
#ifndef T598_FFB_GAIN_PCT
#define T598_FFB_GAIN_PCT 70
#endif
/* Damper: resists fast wheel movement so the spring doesn't make it swing past center. 0 = off */
#ifndef T598_FFB_DAMPER_PCT
#define T598_FFB_DAMPER_PCT 20
#endif
/* Rotation range to force on the wheel, in degrees. 0 = keep the range set on the wheel itself */
#ifndef T598_FFB_RANGE_DEG
#define T598_FFB_RANGE_DEG 0
#endif
/* Game rumble -> wheel vibration strength (percent of the wheel's maximum). 0 = off.
 * OmniPad catches the game's controller vibration (PS5 games, PS5SX2) and plays it on the wheel. */
#ifndef T598_FFB_RUMBLE_PCT
#define T598_FFB_RUMBLE_PCT 25
#endif
/* Wheel's built-in autocenter strength, 0 = not used */
#ifndef T598_FFB_AUTOCENTER_PCT
#define T598_FFB_AUTOCENTER_PCT 30
#endif
/* 1 = skip the T248 setup packets and go straight to the open command */
#ifndef T598_FFB_SKIP_SETUP
#define T598_FFB_SKIP_SETUP 1 /* the T598 ignores FFB after the T248 setup packets */
#endif

/* Packet builders for the T598 (T248 protocol, ported from hid-tmff2 by Kimplul,
 * GPL-2.0-or-later). Fill out[64] with packet number `step` of the sequence and
 * return its length, -1 if this step is turned off (skip it), or 0 when finished. */
int t598_ffb_start_packet(int step, uint8_t out[64]);
int t598_ffb_stop_packet(int step, uint8_t out[64]);
/* Change the rumble vibration (slot 2) while it plays. */
int t598_ffb_rumble_update(uint8_t out[64], uint16_t magnitude, uint16_t period_ms);
/* Map the game's two motors (large 0..255, small on/off) to a magnitude and period. */
void t598_rumble_map(uint8_t large, uint8_t small, uint16_t *magnitude, uint16_t *period_ms);

usb_controller_type_t usb_identify_controller(uint16_t vid, uint16_t pid, const char **name_out);
int usb_init_controller_handshake(int fd, usb_controller_type_t type);
int usb_parse_input_report(usb_controller_type_t type, const uint8_t *data, size_t len, pad_state_t *st);
uint8_t axis16_to_u8(int16_t val, int invert_y);

#endif /* USB_CONTROLLERS_H */
