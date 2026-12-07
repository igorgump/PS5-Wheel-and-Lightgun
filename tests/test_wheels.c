/* Tests for wheels.c: wheel list, HID report descriptor parsing, input mapping,
 * Logitech force feedback packets, and that existing controllers are untouched. */
#include "wheels.h"
#include "usb_controllers.h"
#include <stdio.h>
#include <string.h>

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* A G29-style descriptor: hat (4 bits), 25 buttons, 3 bits padding, 16-bit X,
 * then 8-bit Y, Z, Rz pedals, plus an output report (must not shift the input fields). */
static const uint8_t g29_like[] = {
    0x05, 0x01, 0x09, 0x04, 0xa1, 0x01,
    0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46, 0x3b, 0x01, 0x65, 0x14,
    0x75, 0x04, 0x95, 0x01, 0x81, 0x42,
    0x65, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x19, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x19, 0x81, 0x02,
    0x75, 0x03, 0x95, 0x01, 0x81, 0x03,
    0x05, 0x01, 0x09, 0x30, 0x15, 0x00, 0x27, 0xff, 0xff, 0x00, 0x00,
    0x35, 0x00, 0x47, 0xff, 0xff, 0x00, 0x00, 0x75, 0x10, 0x95, 0x01, 0x81, 0x02,
    0x06, 0x00, 0xff, 0x09, 0x01, 0x75, 0x08, 0x95, 0x07, 0x91, 0x02,
    0x05, 0x01, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xff, 0x00,
    0x75, 0x08, 0x95, 0x03, 0x81, 0x02,
    0xc0
};

/* Build a report for the layout above */
static void g29_report(uint8_t r[11], int hat, uint32_t buttons, uint16_t x, uint8_t y, uint8_t z, uint8_t rz)
{
    uint32_t w = (uint32_t)(hat & 0x0f) | ((buttons & 0x1ffffffu) << 4);
    r[0] = (uint8_t)w; r[1] = (uint8_t)(w >> 8); r[2] = (uint8_t)(w >> 16); r[3] = (uint8_t)(w >> 24);
    r[4] = (uint8_t)x; r[5] = (uint8_t)(x >> 8);
    r[6] = y; r[7] = z; r[8] = rz; r[9] = 0; r[10] = 0;
}

static void test_wheel_list(void)
{
    const wheel_profile_t *g29 = wheel_find(0x046d, 0xc24f);
    CHECK(g29 && g29->supported && g29->ffb == WHEEL_FFB_LOGITECH);
    const wheel_profile_t *g29ps4 = wheel_find(0x046d, 0xc260);
    CHECK(g29ps4 && !g29ps4->supported && g29ps4->hint);
    CHECK(wheel_is_candidate(0x046d, 0xc266));  /* G923 PS: inspector */
    CHECK(wheel_is_candidate(0x046d, 0xc250));  /* unknown Logitech wheel in range */
    CHECK(wheel_is_candidate(0x0eb7, 0x0001));  /* Fanatec */
    CHECK(wheel_is_candidate(0x346e, 0x0006));  /* Moza */
    CHECK(wheel_is_candidate(0x044f, 0xb66e));  /* T300RS */
    /* Not wheels: Logitech gamepads / mice, Thrustmaster flight sticks */
    CHECK(!wheel_is_candidate(0x046d, 0xc21d)); /* F310 */
    CHECK(!wheel_is_candidate(0x046d, 0xc21f)); /* F710 */
    CHECK(!wheel_is_candidate(0x046d, 0xc077)); /* mouse */
    CHECK(!wheel_is_candidate(0x046d, 0xc52b)); /* Unifying receiver */
    CHECK(!wheel_is_candidate(0x044f, 0xb10a)); /* T.16000M */
    CHECK(!wheel_is_candidate(0x054c, 0x0ce6)); /* DualSense */
}

/* Devices the payload already handles must be identified exactly as before, and the
 * wheel code must never take them (it only looks at devices still CTRL_UNKNOWN). */
static void test_existing_untouched(void)
{
    static const struct { uint16_t vid, pid; usb_controller_type_t t; } known[] = {
        { 0x044f, 0xb696, CTRL_THRUSTMASTER_T598 },
        { 0x0079, 0x1802, CTRL_MAYFLASH_BAR },
        { 0x057e, 0x2009, CTRL_NINTENDO_SWITCH_PRO },
        { 0x054c, 0x05c4, CTRL_SONY_DS4 },
        { 0x054c, 0x0268, CTRL_SONY_DS3 },
        { 0x045e, 0x028e, CTRL_XBOX_XINPUT },
        { 0x045e, 0x0b12, CTRL_XBOX_XINPUT },
        { 0x2dc8, 0x310a, CTRL_8BITDO_ADAPTER },
        { 0x0079, 0x0006, CTRL_GENERIC_HID },
        { 0x046d, 0xc24f, CTRL_UNKNOWN },        /* G29: still unknown to the old table */
    };
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        CHECK(usb_identify_controller(known[i].vid, known[i].pid, NULL) == known[i].t);
        if (known[i].t != CTRL_UNKNOWN) {
            const wheel_profile_t *w = wheel_find(known[i].vid, known[i].pid);
            CHECK(w == NULL);
        }
    }
    CHECK(CTRL_WHEEL > CTRL_MAYFLASH_BAR); /* appended: old type numbers unchanged */
}

static void test_descriptor(void)
{
    wheel_layout_t l;
    CHECK(wheel_parse_report_desc(g29_like, sizeof(g29_like), &l) == 1);
    CHECK(l.ok && l.report_id == 0);
    CHECK(l.hat.present && l.hat.bit == 0 && l.hat.size == 4 && l.hat.lmax == 7);
    CHECK(l.button_count == 25);
    CHECK(l.button[0].present && l.button[0].bit == 4 && l.button[0].size == 1);
    CHECK(l.button[24].present && l.button[24].bit == 28);
    CHECK(l.axis[0].present && l.axis[0].bit == 32 && l.axis[0].size == 16 && l.axis[0].lmax == 65535);
    CHECK(l.axis[1].present && l.axis[1].bit == 48 && l.axis[1].lmax == 255);
    CHECK(l.axis[2].present && l.axis[2].bit == 56);
    CHECK(l.axis[5].present && l.axis[5].bit == 64);
    CHECK(!l.axis[3].present && !l.axis[4].present);
    CHECK(l.report_bits == 72);

    /* Logical max written as a 2-byte -1 (0xffff) means 65535 for a 16-bit field */
    static const uint8_t neg_max[] = {
        0x05, 0x01, 0x09, 0x04, 0xa1, 0x01, 0x85, 0x01,
        0x09, 0x30, 0x15, 0x00, 0x26, 0xff, 0xff, 0x75, 0x10, 0x95, 0x01, 0x81, 0x02, 0xc0 };
    CHECK(wheel_parse_report_desc(neg_max, sizeof(neg_max), &l) == 1);
    CHECK(l.report_id == 1 && l.axis[0].lmax == 65535 && l.axis[0].bit == 0);

    /* Signed axis (-32768..32767) */
    static const uint8_t signed_x[] = {
        0x05, 0x01, 0x09, 0x04, 0xa1, 0x01,
        0x09, 0x30, 0x16, 0x00, 0x80, 0x26, 0xff, 0x7f, 0x75, 0x10, 0x95, 0x01, 0x81, 0x02, 0xc0 };
    CHECK(wheel_parse_report_desc(signed_x, sizeof(signed_x), &l) == 1);
    CHECK(l.axis[0].lmin == -32768 && l.axis[0].lmax == 32767);
    uint8_t body[2] = { 0x00, 0x80 };
    CHECK(wheel_field_value(&l.axis[0], body, 2) == -32768);

    /* No steering axis, broken and empty input */
    static const uint8_t no_x[] = { 0x05, 0x09, 0x19, 0x01, 0x29, 0x08, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02 };
    CHECK(wheel_parse_report_desc(no_x, sizeof(no_x), &l) == 0 && !l.ok);
    static const uint8_t truncated[] = { 0x05, 0x01, 0x09, 0x30, 0x27, 0xff };
    CHECK(wheel_parse_report_desc(truncated, sizeof(truncated), &l) == 0);
    CHECK(wheel_parse_report_desc(NULL, 0, &l) == 0);
}

static void test_input(void)
{
    const wheel_profile_t *p = wheel_find(0x046d, 0xc24f);
    wheel_layout_t l;
    wheel_state_t s;
    pad_state_t st;
    uint8_t r[11];
    memset(&s, 0, sizeof(s));
    CHECK(wheel_parse_report_desc(g29_like, sizeof(g29_like), &l) == 1);

    /* At rest: centered, pedals released at 255 (learned as "inverted"), hat null */
    g29_report(r, 8, 0, 0x8000, 255, 255, 255);
    CHECK(wheel_parse_input(p, &l, &s, r, sizeof(r), &st) == 1);
    CHECK(st.lx == 128 && st.ly == 128 && st.l2 == 0 && st.r2 == 0 && st.buttons == 0);

    /* Full gas (Z) and half brake (Rz) */
    g29_report(r, 8, 0, 0x8000, 255, 0, 128);
    wheel_parse_input(p, &l, &s, r, sizeof(r), &st);
    CHECK(st.r2 == 255);
    CHECK(st.l2 >= 120 && st.l2 <= 130);

    /* Steering: full right / full left / small wobble near center stays centered */
    g29_report(r, 8, 0, 0xffff, 255, 255, 255);
    wheel_parse_input(p, &l, &s, r, sizeof(r), &st);
    CHECK(st.lx == 255);
    g29_report(r, 8, 0, 0x0000, 255, 255, 255);
    wheel_parse_input(p, &l, &s, r, sizeof(r), &st);
    CHECK(st.lx == 0);
    memset(&s.steer_active, 0, sizeof(s.steer_active));
    g29_report(r, 8, 0, 0x8000 + 100, 255, 255, 255);
    wheel_parse_input(p, &l, &s, r, sizeof(r), &st);
    CHECK(st.lx == 128);
    /* A real turn jumps past the game's deadzone (anti-deadzone, like the T598) */
    g29_report(r, 8, 0, 0x8000 + 2000, 255, 255, 255);
    wheel_parse_input(p, &l, &s, r, sizeof(r), &st);
    CHECK(st.lx > 128 + 20);

    /* Buttons: 1 Cross, 5 R1, 6 L1, 7 R2 (full gas), 25 PS; hat 2 = right */
    g29_report(r, 2, (1u << 0) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 24), 0x8000, 255, 255, 255);
    wheel_parse_input(p, &l, &s, r, sizeof(r), &st);
    CHECK(st.buttons & PAD_BTN_CROSS);
    CHECK(st.buttons & PAD_BTN_R1);
    CHECK(st.buttons & PAD_BTN_L1);
    CHECK(st.buttons & PAD_BTN_PS);
    CHECK(st.buttons & PAD_DPAD_RIGHT);
    CHECK(!(st.buttons & (PAD_DPAD_UP | PAD_DPAD_DOWN | PAD_DPAD_LEFT)));
    CHECK(st.r2 == 255);
    /* Shifter buttons (13-19) are not mapped */
    g29_report(r, 8, 0x7fu << 12, 0x8000, 255, 255, 255);
    wheel_parse_input(p, &l, &s, r, sizeof(r), &st);
    CHECK(st.buttons == 0);

    /* Too short, or no layout: not parsed */
    CHECK(wheel_parse_input(p, &l, &s, r, 4, &st) == 0);
    wheel_layout_t empty;
    memset(&empty, 0, sizeof(empty));
    CHECK(wheel_parse_input(p, &empty, &s, r, sizeof(r), &st) == 0);

    /* With report IDs, other reports are ignored */
    static const uint8_t with_id[] = {
        0x05, 0x01, 0x09, 0x04, 0xa1, 0x01, 0x85, 0x01,
        0x09, 0x30, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02, 0xc0 };
    CHECK(wheel_parse_report_desc(with_id, sizeof(with_id), &l) == 1);
    uint8_t ok[2] = { 0x01, 0xff }, other[2] = { 0x02, 0xff };
    memset(&s, 0, sizeof(s));
    CHECK(wheel_parse_input(p, &l, &s, ok, 2, &st) == 1 && st.lx == 255);
    CHECK(wheel_parse_input(p, &l, &s, other, 2, &st) == 0);
}

static void test_logitech_ffb(void)
{
    uint8_t o[7];
    /* Default build: no range command, spring at 30%, then enable, then done */
    CHECK(wheel_lg_start_packet(0, o) == -1);
    CHECK(wheel_lg_start_packet(1, o) == 7);
    CHECK(o[0] == 0xfe && o[1] == 0x0d && o[2] == 0x02 && o[3] == 0x02 && o[4] == 0x39 && o[5] == 0 && o[6] == 0);
    CHECK(wheel_lg_start_packet(2, o) == 7 && o[0] == 0x14 && o[1] == 0);
    CHECK(wheel_lg_start_packet(3, o) == 0);
    /* Full strength stays within the wheel's limits (as hid-lg4ff computes it) */
    wheel_lg_autocenter(0xffff, 0, o);
    CHECK(o[0] == 0xfe && o[2] == 0x07 && o[3] == 0x07 && o[4] == 0xff);
    wheel_lg_autocenter(0, 0, o);
    CHECK(o[0] == 0xf5);
    /* Stop: autocenter off, stop force, done */
    CHECK(wheel_lg_stop_packet(0, o) == 7 && o[0] == 0xf5);
    CHECK(wheel_lg_stop_packet(1, o) == 7 && o[0] == 0x13);
    CHECK(wheel_lg_stop_packet(2, o) == 0);
}

/* Logitech G25: compatibility-mode detection by bcdDevice, native-mode command, native profile */
static void test_g25(void)
{
    uint8_t o[7];
    /* G25 in compatibility mode -> switch profile */
    const wheel_profile_t *c = wheel_find_dev(0x046d, 0xc294, 0x1200);
    CHECK(c && c->supported && c->lg_native_switch && c->ffb == WHEEL_FFB_NONE);
    CHECK(wheel_find_dev(0x046d, 0xc294, 0x1234) == NULL || !wheel_find_dev(0x046d, 0xc294, 0x1234)->lg_native_switch); /* G27 */
    CHECK(!wheel_find_dev(0x046d, 0xc294, 0x1238)->lg_native_switch); /* G27 */
    CHECK(!wheel_find_dev(0x046d, 0xc294, 0x1350)->lg_native_switch); /* G29 */
    CHECK(!wheel_find_dev(0x046d, 0xc294, 0x8900)->lg_native_switch); /* G29 (newer) */
    CHECK(!wheel_find_dev(0x046d, 0xc294, 0x1300)->lg_native_switch); /* DFGT */
    CHECK(!wheel_find_dev(0x046d, 0xc294, 0x1000)->lg_native_switch); /* DFP */
    CHECK(!wheel_find_dev(0x046d, 0xc294, 0x0000)->lg_native_switch); /* real DF-EX / unknown */
    CHECK(!wheel_find_dev(0x046d, 0xc294, 0x1000)->supported);        /* others stay inspector-only */
    /* Same product ID from other makers is never switched */
    CHECK(wheel_find_dev(0x044f, 0xc294, 0x1200) == NULL);
    /* Every other device: wheel_find_dev == wheel_find, whatever bcdDevice says */
    CHECK(wheel_find_dev(0x046d, 0xc24f, 0x1200) == wheel_find(0x046d, 0xc24f));
    CHECK(wheel_find_dev(0x044f, 0xb696, 0x1200) == NULL); /* T598 */
    CHECK(wheel_find_dev(0x0079, 0x1802, 0x1200) == NULL); /* DolphinBar */

    /* Native-mode command: EXT_CMD16 from hid-lg4ff, only for the switch profile */
    memset(o, 0xaa, sizeof(o));
    CHECK(wheel_lg_native_packet(c, o) == 7);
    CHECK(o[0] == 0xf8 && o[1] == 0x10 && o[2] == 0 && o[3] == 0 && o[4] == 0 && o[5] == 0 && o[6] == 0);
    CHECK(wheel_lg_native_packet(wheel_find(0x046d, 0xc24f), o) == 0);
    CHECK(wheel_lg_native_packet(NULL, o) == 0);

    /* Native G25 */
    const wheel_profile_t *g = wheel_find(0x046d, 0xc299);
    CHECK(g && g->supported && !g->lg_native_switch && g->ffb == WHEEL_FFB_LOGITECH);
    CHECK(wheel_find_dev(0x046d, 0xc299, 0x1200) == g);
    CHECK(g->gas_axis == 1 && g->brake_axis == 2);

    /* Input through a G25-style layout (same field shapes as the G29 descriptor above) */
    wheel_layout_t l;
    wheel_state_t s;
    pad_state_t st;
    uint8_t r[11];
    CHECK(wheel_parse_report_desc(g29_like, sizeof(g29_like), &l));
    memset(&s, 0, sizeof(s));
    g29_report(r, 8, 0, 0x8000, 255, 255, 255); /* pedals at rest = 255 */
    CHECK(wheel_parse_input(g, &l, &s, r, sizeof(r), &st));
    CHECK(st.r2 == 0 && st.l2 == 0 && st.buttons == 0);
    g29_report(r, 8, (1u << 4) | (1u << 6), 0x8000, 0, 128, 255); /* buttons 5, 7; gas full, brake half */
    CHECK(wheel_parse_input(g, &l, &s, r, sizeof(r), &st));
    CHECK(st.r2 == 255);
    CHECK(st.l2 > 100 && st.l2 < 140);
    CHECK((st.buttons & PAD_BTN_R1) && (st.buttons & PAD_BTN_CROSS));
    g29_report(r, 8, 1u << 8, 0x8000, 255, 255, 255); /* gear 1 (button 9): unmapped */
    CHECK(wheel_parse_input(g, &l, &s, r, sizeof(r), &st));
    CHECK(st.buttons == 0);
}

int main(void)
{
    test_wheel_list();
    test_existing_untouched();
    test_descriptor();
    test_input();
    test_logitech_ffb();
    test_g25();
    printf("test_wheels: %d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
