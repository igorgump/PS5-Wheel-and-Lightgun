/* Host tests for the Mayflash DolphinBar light gun (src/lightgun.c).
 * Reports are the ones the bar sent on a PC in mode 2. */
#include "lightgun.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void mouse(lightgun_t *g, int buttons, int x, int y, long t)
{
    uint8_t r[7] = {0x01, (uint8_t)buttons, (uint8_t)(x & 0xff), (uint8_t)(x >> 8),
                    (uint8_t)(y & 0xff), (uint8_t)(y >> 8), 0};
    assert(lightgun_mouse_report(g, r, sizeof(r), t));
}

static void aim_of(const pad_state_t *st, float *ax, float *ay)
{
    assert(st->has_aim);
    lightgun_quat_aim(st->aim_q, ax, ay);
}

static void test_aim_round_trip(void)
{
    /* PSXS5's own formula must give back the aim we put in */
    for (float ax = -1.0f; ax <= 1.0f; ax += 0.25f)
        for (float ay = -1.0f; ay <= 1.0f; ay += 0.25f) {
            float q[4], bx, by;
            lightgun_aim_quat(ax, ay, q);
            float len = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
            assert(fabsf(len - 1.0f) < 1e-5f);
            lightgun_quat_aim(q, &bx, &by);
            assert(fabsf(bx - ax) < 1e-3f && fabsf(by - ay) < 1e-3f);
        }
    float q[4];
    lightgun_aim_quat(0, 0, q);
    assert(q[3] == 1.0f && q[0] == 0 && q[1] == 0 && q[2] == 0); /* centre = level */
    printf("  [OK] aim -> tilt -> PSXS5's aim gives the same point\n");
}

static void test_reports_and_buttons(void)
{
    lightgun_t g;
    pad_state_t st;
    float ax, ay;
    lightgun_init(&g);

    mouse(&g, 0, 128, 100, 1000);           /* upper-left quarter */
    lightgun_state(&g, &st, 0);
    aim_of(&st, &ax, &ay);
    assert(fabsf(ax + 0.5f) < 0.01f && fabsf(ay + 0.5f) < 0.01f);
    assert(st.buttons == 0 && st.r2 == 0);

    mouse(&g, 1, 140, 100, 1010);           /* B: fire */
    lightgun_state(&g, &st, 0);
    assert(st.r2 == 255);
    mouse(&g, 2, 140, 100, 1020);           /* A */
    lightgun_state(&g, &st, 0);
    assert(st.r2 == 0 && (st.buttons & PAD_BTN_CROSS));

    uint8_t plus[3] = {0x02, 0xe9, 0x00}, minus[3] = {0x02, 0xea, 0x00}, none[3] = {0x02, 0, 0};
    lightgun_mouse_report(&g, plus, 3, 1030);
    lightgun_state(&g, &st, 0);
    assert(st.buttons & PAD_BTN_OPTIONS);
    lightgun_mouse_report(&g, minus, 3, 1040);
    lightgun_state(&g, &st, 0);
    assert(st.buttons & PAD_BTN_TOUCHPAD);
    lightgun_mouse_report(&g, none, 3, 1050);

    /* + held: Options at first, the PS button after a second, nothing after release */
    lightgun_mouse_report(&g, plus, 3, 2000);
    lightgun_state(&g, &st, 2500);
    assert((st.buttons & PAD_BTN_OPTIONS) && !(st.buttons & PAD_BTN_PS));
    lightgun_mouse_report(&g, plus, 3, 2900);   /* repeated report keeps the hold */
    lightgun_state(&g, &st, 3000);
    assert((st.buttons & PAD_BTN_PS) && !(st.buttons & PAD_BTN_OPTIONS));
    lightgun_mouse_report(&g, none, 3, 3100);
    lightgun_state(&g, &st, 3100);
    assert(!(st.buttons & (PAD_BTN_PS | PAD_BTN_OPTIONS)));

    uint8_t kb[8] = {0, 0, 0x52, 0x4f, 0, 0, 0, 0}; /* up + right */
    assert(lightgun_kbd_report(&g, kb, 8));
    lightgun_state(&g, &st, 0);
    assert((st.buttons & (PAD_DPAD_UP | PAD_DPAD_RIGHT)) == (PAD_DPAD_UP | PAD_DPAD_RIGHT));
    uint8_t one[8] = {0, 0, 0x29, 0, 0, 0, 0, 0}, both[8] = {0, 0, 0x29, 0x28, 0, 0, 0, 0};
    lightgun_kbd_report(&g, one, 8);
    lightgun_state(&g, &st, 0);
    assert(st.buttons & PAD_BTN_CIRCLE);
    lightgun_kbd_report(&g, both, 8);
    lightgun_state(&g, &st, 0);
    assert((st.buttons & PAD_BTN_R3) && !(st.buttons & (PAD_BTN_CIRCLE | PAD_BTN_SQUARE)));
    /* Home (sent as the Windows key) = PS */
    uint8_t home[8] = {0x08, 0, 0, 0, 0, 0, 0, 0}, nokeys[8] = {0};
    lightgun_kbd_report(&g, home, 8);
    lightgun_state(&g, &st, 0);
    assert(st.buttons & PAD_BTN_PS);
    lightgun_kbd_report(&g, nokeys, 8);
    lightgun_state(&g, &st, 0);
    assert(!(st.buttons & PAD_BTN_PS));
    /* 1 + 2 held for a second: the PS button */
    lightgun_kbd_report(&g, one, 8);
    lightgun_state(&g, &st, 4000);
    lightgun_kbd_report(&g, both, 8);
    lightgun_state(&g, &st, 5000);
    assert(st.buttons & PAD_BTN_R3);
    lightgun_state(&g, &st, 5600);
    assert((st.buttons & PAD_BTN_R3) && !(st.buttons & PAD_BTN_PS));
    lightgun_state(&g, &st, 6000);
    assert((st.buttons & PAD_BTN_PS) && !(st.buttons & PAD_BTN_R3));
    lightgun_kbd_report(&g, one, 8);
    lightgun_state(&g, &st, 6100);
    assert(!(st.buttons & PAD_BTN_PS));
    printf("  [OK] buttons: B fires (R2), A, +, -, 1, 2, 1+2 re-centre, D-pad\n");
}

static void test_stick_mode(void)
{
    lightgun_t g;
    pad_state_t st;
    lightgun_init(&g);
    uint8_t minus[3] = {0x02, 0xea, 0x00}, none[3] = {0x02, 0, 0};
    uint8_t one[8] = {0, 0, 0x29, 0, 0, 0, 0, 0}, nokey[8] = {0};

    /* - alone is Select, not a switch */
    lightgun_mouse_report(&g, minus, 3, 100);
    lightgun_state(&g, &st, 100);
    assert(!g.stick_mode && (st.buttons & PAD_BTN_TOUCHPAD));
    lightgun_mouse_report(&g, none, 3, 200);

    /* hold 1, press -: stick mode, and that press is not passed on */
    lightgun_kbd_report(&g, one, 8);
    lightgun_mouse_report(&g, minus, 3, 300);
    lightgun_state(&g, &st, 300);
    assert(g.stick_mode && g.mode_changed && !(st.buttons & PAD_BTN_TOUCHPAD));
    lightgun_mouse_report(&g, none, 3, 400);
    lightgun_kbd_report(&g, nokey, 8);

    /* the aim is the stick's position; no tilt */
    mouse(&g, 0, 256, 200, 1000);
    lightgun_state(&g, &st, 1000);
    assert(!st.has_aim && abs(st.lx - 128) <= 1 && abs(st.ly - 128) <= 1);
    lightgun_init(&g); g.stick_mode = 1;
    mouse(&g, 0, 0 + 2, 400 - 2, 2000);             /* lower-left corner */
    lightgun_state(&g, &st, 2000);
    assert(st.lx <= 2 && st.ly >= 253);
    lightgun_init(&g); g.stick_mode = 1;
    mouse(&g, 0, 384, 100, 3000);                   /* three quarters across, a quarter down */
    lightgun_state(&g, &st, 3000);
    assert(abs(st.lx - 192) <= 1 && abs(st.ly - 64) <= 1);

    /* buttons: trigger = Cross (MAME button 1), A = Circle, nothing on R2 */
    mouse(&g, 1, 384, 100, 3010);
    lightgun_state(&g, &st, 3010);
    assert((st.buttons & PAD_BTN_CROSS) && st.r2 == 0);
    mouse(&g, 2, 384, 100, 3020);
    lightgun_state(&g, &st, 3020);
    assert((st.buttons & PAD_BTN_CIRCLE) && !(st.buttons & PAD_BTN_CROSS));

    /* then follow, and back to tilt */
    lightgun_kbd_report(&g, one, 8);
    lightgun_mouse_report(&g, minus, 3, 3900);
    lightgun_state(&g, &st, 3900);
    assert(g.stick_mode == 2);
    lightgun_kbd_report(&g, nokey, 8);
    lightgun_mouse_report(&g, none, 3, 3950);
    lightgun_state(&g, &st, 3950);
    lightgun_kbd_report(&g, one, 8);
    lightgun_mouse_report(&g, minus, 3, 4000);
    lightgun_state(&g, &st, 4000);
    assert(!g.stick_mode && st.has_aim && st.lx == 128);
    lightgun_kbd_report(&g, nokey, 8);
    lightgun_mouse_report(&g, none, 3, 4100);
    lightgun_state(&g, &st, 4100);

    /* the other order: - first, then 1; and + works as well; neither press is passed on */
    lightgun_mouse_report(&g, minus, 3, 5000);
    lightgun_state(&g, &st, 5000);
    assert(!g.stick_mode && (st.buttons & PAD_BTN_TOUCHPAD));
    lightgun_kbd_report(&g, one, 8);
    lightgun_state(&g, &st, 5100);
    assert(g.stick_mode && !(st.buttons & PAD_BTN_TOUCHPAD));
    lightgun_state(&g, &st, 5200);                  /* still held: no second switch */
    assert(g.stick_mode);
    lightgun_mouse_report(&g, none, 3, 5300);
    lightgun_state(&g, &st, 5300);
    uint8_t plus[3] = {0x02, 0xe9, 0x00};
    lightgun_mouse_report(&g, plus, 3, 5400);
    lightgun_state(&g, &st, 5400);
    assert(g.stick_mode == 2 && !(st.buttons & PAD_BTN_OPTIONS));
    printf("  [OK] stick mode: 1 + -/+ switches in any order, aim = left stick, B = Cross\n");
}

/* a game cursor that moves at `speed` screens/s at full stick, read every 16 ms */
static void test_follow_mode(void)
{
    lightgun_t g;
    pad_state_t st;
    lightgun_init(&g);
    g.stick_mode = 2;
    float cx = 0.5f, cy = 0.5f, speed = g.follow_speed;
    long t = 1000;
    mouse(&g, 0, 384, 100, t);                       /* aim: 0.75 across, 0.25 down */
    for (int i = 0; i < 40; i++) {                   /* 0.64 s */
        t += 16;
        mouse(&g, 0, 384, 100, t);
        lightgun_state(&g, &st, t);
        assert(!st.has_aim);
        cx += (st.lx - 128) / 127.5f * speed * 0.016f;
        cy += (st.ly - 128) / 127.5f * speed * 0.016f;
    }
    assert(fabsf(cx - 0.75f) < 0.02f && fabsf(cy - 0.25f) < 0.02f);
    assert(abs(st.lx - 128) <= 3 && abs(st.ly - 128) <= 3);   /* arrived: stick back near the middle */
    /* far moves use the full push */
    mouse(&g, 0, 20, 100, t + 16);
    mouse(&g, 0, 20, 100, t + 32);
    lightgun_state(&g, &st, t + 32);
    assert(st.lx == 0);
    /* aiming at an edge keeps pushing that way */
    lightgun_init(&g); g.stick_mode = 2;
    mouse(&g, 0, 511, 200, 1000);
    lightgun_state(&g, &st, 1000);
    for (int i = 1; i < 30; i++) lightgun_state(&g, &st, 1000 + i * 16);
    assert(st.lx == 255);
    /* ...but not for ever: half a second after the guess got there, the stick is let go */
    for (int i = 30; i < 100; i++) lightgun_state(&g, &st, 1000 + i * 16);
    assert(st.lx == 128 && st.ly == 128);
    /* off the screen (Wii Remote put down): the stick is left alone */
    lightgun_init(&g); g.stick_mode = 2;
    mouse(&g, 0, 100, 200, 1000);
    for (int i = 1; i < 200; i++) { mouse(&g, 0, 0, 400, 1000 + i * 16); lightgun_state(&g, &st, 1000 + i * 16); }
    assert(g.offscreen && st.lx == 128 && st.ly == 128);
    lightgun_init(&g); g.stick_mode = 2;
    lightgun_state(&g, &st, 1000);                    /* no aim seen yet */
    assert(st.lx == 128 && st.ly == 128);

    /* 1 + D-pad up / down: faster / slower, once per press, D-pad and 1 not passed on */
    float s0 = g.follow_speed;
    uint8_t up1[8] = {0, 0, 0x29, 0x52, 0, 0, 0, 0}, dn1[8] = {0, 0, 0x29, 0x51, 0, 0, 0, 0}, one[8] = {0, 0, 0x29, 0, 0, 0, 0, 0};
    lightgun_kbd_report(&g, up1, 8);
    lightgun_state(&g, &st, 3000);
    lightgun_state(&g, &st, 3010);
    assert(fabsf(g.follow_speed - s0 * 1.25f) < 1e-4f && g.speed_changed);
    assert(!(st.buttons & (PAD_DPAD_UP | PAD_BTN_SQUARE)));
    lightgun_kbd_report(&g, one, 8);
    lightgun_state(&g, &st, 3020);
    lightgun_kbd_report(&g, dn1, 8);
    lightgun_state(&g, &st, 3030);
    assert(fabsf(g.follow_speed - s0) < 1e-4f);
    /* - held + up works too, and that - press is not passed on as the touchpad */
    uint8_t minus[3] = {0x02, 0xea, 0x00}, up[8] = {0, 0, 0x52, 0, 0, 0, 0, 0};
    lightgun_kbd_report(&g, (uint8_t[8]){0}, 8);
    lightgun_state(&g, &st, 3040);
    lightgun_mouse_report(&g, minus, 3, 3050);
    lightgun_kbd_report(&g, up, 8);
    lightgun_state(&g, &st, 3060);
    assert(fabsf(g.follow_speed - s0 * 1.25f) < 1e-4f);
    assert(!(st.buttons & (PAD_DPAD_UP | PAD_BTN_TOUCHPAD)));
    lightgun_kbd_report(&g, (uint8_t[8]){0}, 8);
    lightgun_state(&g, &st, 3070);
    assert(!(st.buttons & PAD_BTN_TOUCHPAD) && g.stick_mode == 2);   /* still held, still eaten */
    printf("  [OK] follow mode: the stick brings a speed-type cursor to the aim; 1 + up/down = speed\n");
}

static void test_glitches(void)
{
    lightgun_t g;
    pad_state_t st;
    float ax, ay;
    lightgun_init(&g);
    mouse(&g, 0, 256, 200, 1000);           /* centre */

    /* the capture's glitch: one sample at the top edge, then back */
    mouse(&g, 0, 300, 0, 1008);
    mouse(&g, 0, 258, 202, 1016);
    lightgun_state(&g, &st, 0);
    aim_of(&st, &ax, &ay);
    assert(fabsf(ax) < 0.02f && fabsf(ay) < 0.02f && !g.offscreen);

    /* a single far jump inside the screen is ignored... */
    mouse(&g, 0, 460, 30, 1024);
    assert(g.x == 258 && g.y == 202);
    /* ...unless the next sample agrees */
    mouse(&g, 0, 462, 32, 1032);
    assert(g.x == 462 && g.y == 32);

    /* aiming off the screen: the edge held for a second */
    mouse(&g, 0, 512, 150, 2000);
    mouse(&g, 0, 512, 150, 2500);
    assert(!g.offscreen);
    mouse(&g, 0, 512, 150, 3100);
    assert(g.offscreen);
    lightgun_state(&g, &st, 0);
    aim_of(&st, &ax, &ay);
    assert(ax > 1.0f);                      /* PSXS5: off screen */
    mouse(&g, 0, 400, 150, 3200);           /* back on the screen */
    assert(!g.offscreen);

    /* the log's case: Y stuck at the bottom while X moves - the aim follows X, no "off screen" */
    lightgun_init(&g);
    mouse(&g, 0, 200, 300, 5000);
    for (int i = 0; i < 40; i++)
        mouse(&g, 0, 200 + i * 2, 400, 5010 + i * 10);
    assert(!g.offscreen);
    assert(g.x == 278 && g.y == 300);       /* Y keeps its last good value */
    printf("  [OK] glitch filter and off-screen\n");
}

static void test_smoothing(void)
{
    lightgun_t g;
    lightgun_init(&g);
    mouse(&g, 0, 256, 200, 1000);
    /* hand shake: +-3 around the same spot */
    float worst = 0;
    for (int i = 0; i < 50; i++) {
        mouse(&g, 0, 256 + ((i & 1) ? 3 : -3), 200 + ((i & 1) ? -3 : 3), 1010 + i * 10);
        float e = fabsf(g.fx - 256.0f);
        if (i > 5 && e > worst) worst = e;
    }
    assert(worst < 2.0f);
    /* a real move arrives within a few samples */
    for (int i = 0; i < 4; i++)
        mouse(&g, 0, 400, 100, 2000 + i * 10);
    assert(fabsf(g.fx - 400.0f) < 6.0f && fabsf(g.fy - 100.0f) < 6.0f);
    printf("  [OK] smoothing: shake averaged, real moves follow\n");
}

static void test_motion(void)
{
    PadData d;
    float prev[4], q[4];
    memset(&d, 0, sizeof(d));
    lightgun_aim_quat(0, 0, prev);
    lightgun_aim_quat(-1.0f, 0, q);         /* turn to the left edge in 0.1 s */
    lightgun_fill_motion(&d, q, prev, 0.1f, 1);
    /* turning left = positive about y: 0.42 rad in 0.1 s */
    assert(fabsf(d.angvel_y - 4.2f) < 0.01f && fabsf(d.angvel_x) < 1e-4f && fabsf(d.angvel_z) < 1e-4f);
    assert(d.orient_w == q[3] && d.orient_y == q[1]);
    assert(prev[1] == q[1]);
    /* gravity stays 1 g and turning about the vertical keeps it on z */
    assert(fabsf(d.accel_x * d.accel_x + d.accel_y * d.accel_y + d.accel_z * d.accel_z - 1.0f) < 1e-4f);

    memset(&d, 0, sizeof(d));
    lightgun_fill_motion(&d, q, prev, 0.004f, 0);  /* no change: no turning, orientation untouched */
    assert(d.angvel_x == 0 && d.angvel_y == 0 && d.angvel_z == 0 && d.orient_w == 0);
    printf("  [OK] turning speed and gravity\n");
}

int main(void)
{
    printf("Testing the Mayflash light gun...\n");
    test_aim_round_trip();
    test_reports_and_buttons();
    test_stick_mode();
    test_follow_mode();
    test_glitches();
    test_smoothing();
    test_motion();
    printf("All light gun tests passed!\n");
    return 0;
}
