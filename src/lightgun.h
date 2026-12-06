#ifndef LIGHTGUN_H
#define LIGHTGUN_H

/* Mayflash DolphinBar (USB 0079:1802, mode 2) as a light gun.
 *
 * In its mouse modes the bar works out where the Wii Remote points and reports it
 * as an absolute USB mouse (X 0..512, Y 0..400), plus keys for the other buttons:
 *   interface 1, report 1: mouse   [01, buttons, X lo, X hi, Y lo, Y hi, wheel]
 *   interface 1, report 2: media   [02, usage lo, usage hi]   (+ = 0xE9, - = 0xEA)
 *   interface 0:           keyboard boot report [mods, 0, key1..key6]
 *
 * OmniPad turns the pointing position into a tilt of the virtual DualSense
 * (its motion-sensor orientation), the way PSXS5 aims its light gun: about 24
 * degrees left/right and 15 degrees up/down reach the edges of the picture. */

#include "pad_types.h"
#include <stdint.h>
#include <stddef.h>

#define LIGHTGUN_VID 0x0079
#define LIGHTGUN_PID 0x1802

#define LIGHTGUN_MAX_X 512
#define LIGHTGUN_MAX_Y 400

/* PSXS5's light gun: the tilt (radians) that reaches the picture's edges */
#ifndef LIGHTGUN_YAW_RANGE
#define LIGHTGUN_YAW_RANGE 0.42f
#endif
#ifndef LIGHTGUN_PITCH_RANGE
#define LIGHTGUN_PITCH_RANGE 0.26f
#endif

/* 1 = also write the orientation itself into the virtual pad's data;
 * 0 = leave it level and send only the turning speed (gyro) and gravity. */
#ifndef LIGHTGUN_WRITE_ORIENT
#define LIGHTGUN_WRITE_ORIENT 1
#endif

/* The bar loses the sensor bar's lights for a moment now and then and reports
 * an edge of the screen (often the bottom, Y = 400, while X keeps moving).
 * A single edge sample is ignored; an edge held this long counts as off screen.
 * (2 on the Wii Remote reloads too.) */
#ifndef LIGHTGUN_EDGE_MS
#define LIGHTGUN_EDGE_MS 1000
#endif
/* Smoothing: small movements are averaged (hand shake), big ones pass at once.
 * Base share of each new sample in percent. */
#ifndef LIGHTGUN_SMOOTH_PCT
#define LIGHTGUN_SMOOTH_PCT 30
#endif
/* A single sample this far (fraction of the screen) from the last one is a
 * glitch unless the next sample agrees with it. */
#define LIGHTGUN_JUMP 0.25f
/* Follow mode: the game's cursor speed at full stick push (screens per second) to
 * start with, and how fast the stick closes the gap (seconds) */
#ifndef LIGHTGUN_FOLLOW_SPEED
#define LIGHTGUN_FOLLOW_SPEED 1.5f
#endif
#define LIGHTGUN_FOLLOW_TAU 0.05f
/* The aiming mode at start: 2 = follow (default; PS2 games on a DualShock, Dreamcast),
 * 1 = stick (MAME, PS5SX2 GunCon 2), 0 = tilt (PSXS5). 1 + (+ or -) on the Wii Remote
 * switches tilt -> stick -> follow -> tilt. */
#ifndef LIGHTGUN_START_STICK
#define LIGHTGUN_START_STICK 2
#endif
/* Holding + this long is the PS button (so is 1 + 2 held, and Home if the bar sends it) */
#ifndef LIGHTGUN_PS_HOLD_MS
#define LIGHTGUN_PS_HOLD_MS 1000
#endif

typedef struct {
    int      have;          /* an aim has been seen */
    int      x, y;          /* accepted aim, 0..MAX */
    float    fx, fy;        /* smoothed aim, 0..MAX */
    int      pend, pend_x, pend_y;
    long     edge_since;    /* ms, 0 = not at an edge */
    int      edge_n;        /* edge samples in a row */
    int      offscreen;
    uint8_t  mouse_buttons; /* bit 0 = B (trigger), bit 1 = A */
    uint16_t media;         /* 0xE9 (+), 0xEA (-), 0 = none */
    long     media_since;   /* ms when the current media key went down */
    long     combo_since;   /* ms when 1 + 2 went down together, 0 = not held */
    /* Stick mode (for RetroArch's MAME and other apps without gyro aiming): the aim is
     * the left stick's position, B = Cross, A = Circle. Hold 1 and press - to switch. */
    int      stick_mode;
    int      media_eaten;   /* this + / - press switched the mode: not passed on */
    int      toggle_latch;  /* 1 and + / - were held together at the last state */
    int      mode_changed;  /* set when the mode switches, for the caller's log */
    /* Follow mode (stick_mode 2), for games where the stick moves the cursor at a speed
     * (PS2 games on a DualShock, Dreamcast): OmniPad keeps its own guess of where the
     * game's cursor is and pushes the stick until that guess reaches the aim. */
    float    ex, ey;        /* guessed cursor, 0..1 */
    float    sx, sy;        /* stick sent last time, -1..1 */
    float    edge_left_x, edge_left_y; /* s of extra push left at an edge */
    long     follow_t;      /* ms of the last follow step, 0 = none yet */
    float    follow_speed;  /* screens per second at full push; 1 + D-pad up/down changes it */
    int      speed_latch;
    int      speed_changed; /* set when the speed changes, for the caller's log */
    int      keys_changed;  /* set when the keyboard keys change, for the caller's log */
    uint8_t  keys[6];       /* HID usages held (keyboard interface) */
    uint8_t  mods;          /* keyboard modifier byte (0x08 / 0x80 = Windows key: Home?) */
} lightgun_t;

void lightgun_init(lightgun_t *g);
/* A report from interface 1 (mouse or media). Returns 1 if it was understood. */
int  lightgun_mouse_report(lightgun_t *g, const uint8_t *r, size_t n, long now_ms);
/* A report from interface 0 (keyboard). Returns 1 if it was understood. */
int  lightgun_kbd_report(lightgun_t *g, const uint8_t *r, size_t n);
/* Fill a controller state: buttons and the aim as a tilt. */
void lightgun_state(lightgun_t *g, pad_state_t *st, long now_ms);

/* The aim (-1..1 across the picture, +y down) as an orientation quaternion (x, y, z, w). */
void lightgun_aim_quat(float ax, float ay, float q[4]);
/* Inverse of PSXS5's aim_from_motion, used by the tests. */
void lightgun_quat_aim(const float q[4], float *ax, float *ay);
/* Fill the motion part of the pad data for the target orientation `q`:
 * turning speed from `prev` to `q` over dt seconds, gravity, and (if write_orient)
 * the orientation. Updates prev to q. */
void lightgun_fill_motion(PadData *d, const float q[4], float prev[4], float dt, int write_orient);

#endif
