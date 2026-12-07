#include "wheels.h"

#if WHEELS_ENABLE

#include "usb_controllers.h" /* T598_STEER_* tuning, shared with the T598 */
#include <string.h>

/* ---------------------------------------------------------------------------
 * Known wheels
 * ------------------------------------------------------------------------- */

#define LG_VID 0x046d
#define TM_VID 0x044f
#define FANATEC_VID 0x0eb7
#define MOZA_VID 0x346e

/* Logitech G29 in PS3 mode (switch on the wheel set to PS3). The PS5 itself only uses
 * the PS4 position, so taking the wheel over in PS3 mode doesn't take it away from games
 * with real wheel support. Button numbers follow the usual G29 PC mapping. */
#define G29_BUTTONS {                                                                 \
    PAD_BTN_CROSS, PAD_BTN_SQUARE, PAD_BTN_CIRCLE, PAD_BTN_TRIANGLE, /* 1-4  */       \
    PAD_BTN_R1, PAD_BTN_L1,                                          /* 5-6 paddles */\
    PAD_BTN_R2, PAD_BTN_L2,                                          /* 7-8  */       \
    PAD_BTN_SHARE, PAD_BTN_OPTIONS, PAD_BTN_R3, PAD_BTN_L3,          /* 9-12 */       \
    0, 0, 0, 0, 0, 0, 0,                                             /* 13-19 shifter */\
    0, 0,                                                            /* 20 +, 21 - */ \
    0, 0,                                                            /* 22-23 dial */ \
    PAD_BTN_CROSS,                                                   /* 24 enter */   \
    PAD_BTN_PS,                                                      /* 25 PS */      \
    0, 0, 0, 0, 0, 0, 0 }

/* Logitech G25 in native mode. Not checked on a real G25 yet: a best guess at the usual
 * PC numbering (1-4 black shifter buttons, 5-6 paddles, 7-8 wheel buttons, 9-15 gears,
 * 16-19 red shifter buttons). Gears are left unmapped. A tester's log will confirm it. */
#define G25_BUTTONS {                                                                 \
    PAD_BTN_CROSS, PAD_BTN_SQUARE, PAD_BTN_CIRCLE, PAD_BTN_TRIANGLE, /* 1-4 shifter */\
    PAD_BTN_R1, PAD_BTN_L1,                                          /* 5-6 paddles */\
    PAD_BTN_CROSS, PAD_BTN_CIRCLE,                                   /* 7-8 wheel   */\
    0, 0, 0, 0, 0, 0, 0,                                             /* 9-15 gears  */\
    PAD_BTN_OPTIONS, PAD_BTN_SHARE, PAD_BTN_R3, PAD_BTN_L3,          /* 16-19 red   */\
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }

/* A G25 starts in compatibility mode (046d:c294, 200 degrees, combined pedals). It is
 * taken over only to send it Linux hid-lg4ff's EXT_CMD16 "native mode" command; it then
 * reconnects as 046d:c299 (900 degrees, separate pedals) and is used from there. */
static const wheel_profile_t s_g25_compat = {
    LG_VID, 0xc294, "Logitech G25 (compatibility mode)", 1, NULL,
    WHEEL_AXIS_NONE, WHEEL_AXIS_NONE, WHEEL_AXIS_NONE, {0}, WHEEL_FFB_NONE, 1 };

static const wheel_profile_t s_wheels[] = {
    /* Supported (experimental) */
    { LG_VID, 0xc24f, "Logitech G29 (PS3 mode)", 1, NULL,
      2 /* Z = gas */, 5 /* Rz = brake */, 1 /* Y = clutch */, G29_BUTTONS, WHEEL_FFB_LOGITECH, 0 },
    { LG_VID, 0xc299, "Logitech G25", 1, NULL,
      1 /* Y = gas */, 2 /* Z = brake */, 5 /* Rz = clutch */, G25_BUTTONS, WHEEL_FFB_LOGITECH, 0 },

    /* Inspector only, for now */
    { LG_VID, 0xc260, "Logitech G29 (PS4 mode)", 0,
      "Set the G29 switch to PS3 to use it with OmniPad", 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc266, "Logitech G923 (PlayStation)", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc267, "Logitech G923 (PlayStation)", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc261, "Logitech G920 (Xbox mode)", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc262, "Logitech G920", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc26d, "Logitech G923 (Xbox)", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc26e, "Logitech G923 (Xbox)", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc294, "Logitech wheel (compatibility mode)", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc298, "Logitech Driving Force Pro", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc29a, "Logitech Driving Force GT", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { LG_VID, 0xc29b, "Logitech G27", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb66d, "Thrustmaster T300RS", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb66e, "Thrustmaster T300RS", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb66f, "Thrustmaster T300RS", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb669, "Thrustmaster TX", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb677, "Thrustmaster T150", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb67f, "Thrustmaster TMX", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb689, "Thrustmaster TS-PC", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
    { TM_VID, 0xb692, "Thrustmaster TS-XW", 0, NULL, 0, 0, 0, {0}, WHEEL_FFB_NONE, 0 },
};

const wheel_profile_t *wheel_find(uint16_t vid, uint16_t pid)
{
    for (size_t i = 0; i < sizeof(s_wheels) / sizeof(s_wheels[0]); i++)
        if (s_wheels[i].vid == vid && s_wheels[i].pid == pid) return &s_wheels[i];
    return NULL;
}

const wheel_profile_t *wheel_find_dev(uint16_t vid, uint16_t pid, uint16_t bcd)
{
    /* hid-lg4ff identifies the real wheel behind c294 by bcdDevice, checking G29, DFGT and
     * G27 before G25 (a G27 also matches the G25 test). Only the G25 is switched here. */
    if (vid == LG_VID && pid == 0xc294 &&
        (bcd & 0xfff8) != 0x1350 && (bcd & 0xff00) != 0x8900 &&   /* G29 */
        (bcd & 0xff00) != 0x1300 &&                               /* DFGT */
        (bcd & 0xfff0) != 0x1230 &&                               /* G27 */
        (bcd & 0xff00) == 0x1200)                                 /* G25 */
        return &s_g25_compat;
    return wheel_find(vid, pid);
}

int wheel_lg_native_packet(const wheel_profile_t *p, uint8_t out[7])
{
    if (!p || !p->lg_native_switch) return 0;
    memset(out, 0, 7);
    out[0] = 0xf8; out[1] = 0x10; /* EXT_CMD16: G25 native mode */
    return 7;
}

int wheel_is_candidate(uint16_t vid, uint16_t pid)
{
    if (wheel_find(vid, pid)) return 1;
    /* Logitech wheels live in these product ranges (gamepads, mice and keyboards don't) */
    if (vid == LG_VID) return (pid >= 0xc24f && pid <= 0xc26f) || (pid >= 0xc293 && pid <= 0xc29c);
    if (vid == TM_VID) return pid >= 0xb650 && pid <= 0xb6ff;
    return vid == FANATEC_VID || vid == MOZA_VID;
}

/* ---------------------------------------------------------------------------
 * HID report descriptor parser (just enough for wheels)
 * ------------------------------------------------------------------------- */

#define MAX_IDS 8 /* report IDs tracked; the layouts live on the stack (~4 KB) */

typedef struct {
    uint16_t page;
    int32_t  lmin, lmax;
    uint32_t size, count;
    uint8_t  id;
} hid_globals_t;

static int32_t item_signed(uint32_t v, int n)
{
    if (n == 1) return (int8_t)v;
    if (n == 2) return (int16_t)v;
    return (int32_t)v;
}

int wheel_parse_report_desc(const uint8_t *d, size_t n, wheel_layout_t *out)
{
    /* Layouts are collected per report ID; the one with the X axis wins. */
    wheel_layout_t per_id[MAX_IDS];
    uint8_t ids[MAX_IDS];
    uint16_t bits[MAX_IDS];
    int n_ids = 0;
    hid_globals_t g, stack[4];
    int sp = 0;
    uint32_t usages[16];
    int n_usages = 0;
    uint32_t umin = 0, umax = 0;
    int have_range = 0;

    memset(out, 0, sizeof(*out));
    memset(per_id, 0, sizeof(per_id));
    memset(&g, 0, sizeof(g));
    if (!d || n == 0) return 0;

    size_t i = 0;
    while (i < n) {
        uint8_t prefix = d[i++];
        if (prefix == 0xfe) { /* long item: skip */
            if (i + 2 > n) break;
            i += 2 + d[i];
            continue;
        }
        int sz = prefix & 3;
        if (sz == 3) sz = 4;
        if (i + (size_t)sz > n) break;
        uint32_t v = 0;
        for (int k = 0; k < sz; k++) v |= (uint32_t)d[i + k] << (8 * k);
        i += (size_t)sz;
        int type = (prefix >> 2) & 3, tag = prefix >> 4;

        if (type == 1) { /* global */
            switch (tag) {
            case 0x0: g.page = (uint16_t)v; break;
            case 0x1: g.lmin = item_signed(v, sz); break;
            case 0x2: g.lmax = item_signed(v, sz); break;
            case 0x7: g.size = v; break;
            case 0x8: g.id = (uint8_t)v; break;
            case 0x9: g.count = v; break;
            case 0xa: if (sp < 4) stack[sp++] = g; break;
            case 0xb: if (sp > 0) g = stack[--sp]; break;
            default: break;
            }
        } else if (type == 2) { /* local */
            if (tag == 0x0 && n_usages < 16) usages[n_usages++] = sz == 4 ? v : ((uint32_t)g.page << 16) | v;
            else if (tag == 0x1) { umin = sz == 4 ? v : ((uint32_t)g.page << 16) | v; have_range = 1; }
            else if (tag == 0x2) { umax = sz == 4 ? v : ((uint32_t)g.page << 16) | v; have_range = 1; }
        } else if (type == 0) { /* main */
            if (tag == 0x8) { /* Input (Output and Feature reports have their own bit counters: ignored) */
                /* find this report ID's bit counter */
                int slot = -1;
                for (int k = 0; k < n_ids; k++) if (ids[k] == g.id) slot = k;
                if (slot < 0 && n_ids < MAX_IDS) { slot = n_ids++; ids[slot] = g.id; bits[slot] = 0; per_id[slot].report_id = g.id; }
                if (slot >= 0) {
                    wheel_layout_t *L = &per_id[slot];
                    int32_t lmin = g.lmin, lmax = g.lmax;
                    if (lmax < lmin) lmax = (int32_t)(lmax & (g.size >= 32 ? 0xffffffffu : ((1u << g.size) - 1)));
                    for (uint32_t f = 0; f < g.count; f++) {
                        uint16_t bit = (uint16_t)(bits[slot] + f * g.size);
                        uint32_t u;
                        if (v & 1) continue; /* constant: padding */
                        if (n_usages > 0) u = usages[f < (uint32_t)n_usages ? f : (uint32_t)n_usages - 1];
                        else if (have_range) { u = umin + f; if (u > umax) u = umax; }
                        else continue;
                        wheel_field_t fld = { 1, bit, (uint8_t)g.size, lmin, lmax };
                        uint16_t page = (uint16_t)(u >> 16), usage = (uint16_t)u;
                        if (page == 0x01 && usage >= 0x30 && usage < 0x30 + WHEEL_AXES) {
                            if (!L->axis[usage - 0x30].present) L->axis[usage - 0x30] = fld;
                        } else if (page == 0x01 && usage == 0x39) {
                            if (!L->hat.present) L->hat = fld;
                        } else if (page == 0x09 && usage >= 1 && usage <= WHEEL_BUTTONS) {
                            if (!L->button[usage - 1].present) L->button[usage - 1] = fld;
                            if ((int)usage > L->button_count) L->button_count = usage;
                        }
                    }
                }
                if (slot >= 0) {
                    bits[slot] = (uint16_t)(bits[slot] + g.size * g.count);
                    per_id[slot].report_bits = bits[slot];
                }
            }
            n_usages = 0; have_range = 0; umin = umax = 0;
        }
    }

    for (int k = 0; k < n_ids; k++) {
        if (per_id[k].axis[0].present) {
            *out = per_id[k];
            out->ok = 1;
            return 1;
        }
    }
    return 0;
}

int32_t wheel_field_value(const wheel_field_t *f, const uint8_t *body, size_t body_len)
{
    if (!f->present || f->size == 0 || f->size > 32) return 0;
    if ((size_t)(f->bit + f->size + 7) / 8 > body_len) return 0;
    uint32_t v = 0;
    for (int b = 0; b < f->size; b++) {
        int pos = f->bit + b;
        if (body[pos >> 3] & (1u << (pos & 7))) v |= 1u << b;
    }
    if (f->lmin < 0 && f->size < 32 && (v & (1u << (f->size - 1))))
        v |= ~((1u << f->size) - 1); /* sign-extend */
    return (int32_t)v;
}

/* ---------------------------------------------------------------------------
 * Input report -> controller state
 * ------------------------------------------------------------------------- */

/* 0..1 position of a field inside its logical range, as 0..65535 */
static int32_t field_frac16(const wheel_field_t *f, int32_t v)
{
    int64_t span = (int64_t)f->lmax - f->lmin;
    if (span <= 0) return 0;
    int64_t x = ((int64_t)v - f->lmin) * 65535 / span;
    return (int32_t)(x < 0 ? 0 : (x > 65535 ? 65535 : x));
}

static uint8_t pedal_value(const wheel_layout_t *l, wheel_state_t *s, uint8_t axis,
                           const uint8_t *body, size_t blen)
{
    if (axis >= WHEEL_AXES || !l->axis[axis].present) return 0;
    const wheel_field_t *f = &l->axis[axis];
    int32_t frac = field_frac16(f, wheel_field_value(f, body, blen));
    if (!s->pedal_seen[axis]) {
        /* A pedal starts released: whichever end it rests at means "released" */
        s->pedal_seen[axis] = 1;
        s->pedal_inverted[axis] = frac > 32767;
    }
    if (s->pedal_inverted[axis]) frac = 65535 - frac;
    uint8_t out = (uint8_t)(frac >> 8);
    return out < 4 ? 0 : out; /* small deadzone against pedal noise */
}

int wheel_parse_input(const wheel_profile_t *p, const wheel_layout_t *l, wheel_state_t *s,
                      const uint8_t *data, size_t len, pad_state_t *st)
{
    if (!p || !l || !l->ok || !s || !data || !st) return 0;
    const uint8_t *body = data;
    size_t blen = len;
    if (l->report_id) {
        if (len < 1 || data[0] != l->report_id) return 0;
        body++; blen--;
    }
    const wheel_field_t *x = &l->axis[0];
    if ((size_t)(x->bit + x->size + 7) / 8 > blen) return 0;

    pad_state_neutral(st);

    /* Steering -> left stick X, same feel as the T598 (gain, center hold, anti-deadzone) */
    int steer = field_frac16(x, wheel_field_value(x, body, blen)) - 32768;
    steer = steer * T598_STEER_GAIN_PCT / 100;
    if (steer < -32767) steer = -32767;
    if (steer > 32767) steer = 32767;
    int mag = steer < 0 ? -steer : steer;
    if (s->steer_active) {
        if (mag < T598_STEER_CENTER_DZ / 2) s->steer_active = 0;
    } else if (mag > T598_STEER_CENTER_DZ) {
        s->steer_active = 1;
    }
    if (!s->steer_active) {
        steer = 0;
    } else {
        const int start = 32767 * T598_STEER_ANTIDEADZONE_PCT / 100;
        int over = mag > T598_STEER_CENTER_DZ ? mag - T598_STEER_CENTER_DZ : 0;
        mag = start + over * (32767 - start) / (32767 - T598_STEER_CENTER_DZ);
        steer = steer < 0 ? -mag : mag;
    }
    st->lx = (uint8_t)((steer + 32768) >> 8);

    st->r2 = pedal_value(l, s, p->gas_axis, body, blen);
    st->l2 = pedal_value(l, s, p->brake_axis, body, blen);

    for (int b = 0; b < WHEEL_BUTTONS; b++) {
        if (!l->button[b].present || !p->buttons[b]) continue;
        if (!wheel_field_value(&l->button[b], body, blen)) continue;
        st->buttons |= p->buttons[b];
        if (p->buttons[b] & PAD_BTN_R2) st->r2 = 255;
        if (p->buttons[b] & PAD_BTN_L2) st->l2 = 255;
    }

    if (l->hat.present) {
        int32_t h = wheel_field_value(&l->hat, body, blen) - l->hat.lmin;
        static const uint32_t dirs[8] = {
            PAD_DPAD_UP, PAD_DPAD_UP | PAD_DPAD_RIGHT, PAD_DPAD_RIGHT, PAD_DPAD_DOWN | PAD_DPAD_RIGHT,
            PAD_DPAD_DOWN, PAD_DPAD_DOWN | PAD_DPAD_LEFT, PAD_DPAD_LEFT, PAD_DPAD_UP | PAD_DPAD_LEFT };
        if (h >= 0 && h < 8 && h <= l->hat.lmax - l->hat.lmin) st->buttons |= dirs[h];
    }
    return 1;
}

/* ---------------------------------------------------------------------------
 * Logitech force feedback (classic 7-byte commands, as in Linux hid-lg4ff)
 * ------------------------------------------------------------------------- */

static int pkt7(uint8_t out[7], uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e)
{
    out[0] = a; out[1] = b; out[2] = c; out[3] = d; out[4] = e; out[5] = 0; out[6] = 0;
    return 7;
}

void wheel_lg_autocenter(uint16_t magnitude, int step, uint8_t out[7])
{
    if (step == 1) { pkt7(out, 0x14, 0, 0, 0, 0); return; } /* activate autocenter */
    if (magnitude == 0) { pkt7(out, 0xf5, 0, 0, 0, 0); return; } /* autocenter off */
    uint32_t a, b;
    if (magnitude <= 0xaaaa) {
        a = 0x0cu * magnitude;
        b = 0x80u * magnitude;
    } else {
        a = 0x0cu * 0xaaaa + 0x06u * (magnitude - 0xaaaa);
        b = 0x80u * 0xaaaa + 0xffu * (magnitude - 0xaaaa);
    }
    a >>= 1; /* non-MOMO wheels */
    pkt7(out, 0xfe, 0x0d, (uint8_t)(a / 0xaaaa), (uint8_t)(a / 0xaaaa), (uint8_t)(b / 0xaaaa));
}

int wheel_lg_start_packet(int step, uint8_t out[7])
{
    int pct = WHEEL_LG_SPRING_PCT < 0 ? 0 : (WHEEL_LG_SPRING_PCT > 100 ? 100 : WHEEL_LG_SPRING_PCT);
    switch (step) {
    case 0: {
        if (WHEEL_LG_RANGE_DEG <= 0) return -1;
        int deg = WHEEL_LG_RANGE_DEG < 40 ? 40 : (WHEEL_LG_RANGE_DEG > 900 ? 900 : WHEEL_LG_RANGE_DEG);
        return pkt7(out, 0xf8, 0x81, (uint8_t)(deg & 0xff), (uint8_t)(deg >> 8), 0);
    }
    case 1:
        if (pct == 0) return -1;
        wheel_lg_autocenter((uint16_t)(0xffff * pct / 100), 0, out);
        return 7;
    case 2:
        if (pct == 0) return -1;
        wheel_lg_autocenter(1, 1, out);
        return 7;
    default:
        return 0;
    }
}

int wheel_lg_stop_packet(int step, uint8_t out[7])
{
    switch (step) {
    case 0: return pkt7(out, 0xf5, 0, 0, 0, 0); /* autocenter off */
    case 1: return pkt7(out, 0x13, 0, 0, 0, 0); /* stop force slot */
    default: return 0;
    }
}

#endif /* WHEELS_ENABLE */
