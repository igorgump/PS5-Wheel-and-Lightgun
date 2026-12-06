#include "lightgun.h"

#include <math.h>
#include <string.h>

void lightgun_init(lightgun_t *g)
{
    memset(g, 0, sizeof(*g));
    g->x = LIGHTGUN_MAX_X / 2;
    g->y = LIGHTGUN_MAX_Y / 2;
    g->fx = (float)g->x;
    g->fy = (float)g->y;
    g->stick_mode = LIGHTGUN_START_STICK;
    g->ex = g->ey = 0.5f;
    g->follow_speed = LIGHTGUN_FOLLOW_SPEED;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* one axis of follow mode: aim t and guess *e (0..1), last stick *s; returns the new stick */
static float follow_axis(float t, float *e, float *s, float speed, float dt, float *edge_left)
{
    *e = clampf(*e + *s * speed * dt, 0.0f, 1.0f);   /* where the last push took the cursor */
    float out;
    if (t <= 0.02f || t >= 0.98f) {
        /* at an edge: push on a little longer than the guess needs, so the game's cursor
         * lands there too and the guess is right again - then let go of the stick */
        float edge = t <= 0.02f ? 0.0f : 1.0f;
        if (*e != edge) *edge_left = 0.5f;
        else *edge_left -= dt;
        out = *edge_left > 0 ? (edge == 0.0f ? -1.0f : 1.0f) : 0.0f;
    } else {
        *edge_left = 0.5f;
        out = clampf((t - *e) / (speed * LIGHTGUN_FOLLOW_TAU), -1.0f, 1.0f);
    }
    *s = out;
    return out;
}

static int at_edge(int x, int y)
{
    return x <= 0 || x >= LIGHTGUN_MAX_X || y <= 0 || y >= LIGHTGUN_MAX_Y;
}

static float dist(int x1, int y1, int x2, int y2)
{
    float dx = fabsf((float)(x1 - x2)) / LIGHTGUN_MAX_X;
    float dy = fabsf((float)(y1 - y2)) / LIGHTGUN_MAX_Y;
    return dx > dy ? dx : dy;
}

static void accept(lightgun_t *g, int x, int y)
{
    g->x = x; g->y = y; g->pend = 0;
    if (!g->have) {
        g->have = 1;
        g->fx = (float)x; g->fy = (float)y;
        return;
    }
    /* hand shake is averaged out; a real move passes at once */
    float d = dist(x, y, (int)(g->fx + 0.5f), (int)(g->fy + 0.5f));
    float a = LIGHTGUN_SMOOTH_PCT / 100.0f + d * 10.0f;
    if (a > 1.0f) a = 1.0f;
    g->fx += ((float)x - g->fx) * a;
    g->fy += ((float)y - g->fy) * a;
}

static void take_aim(lightgun_t *g, int x, int y, long now_ms)
{
    if (at_edge(x, y)) {
        /* one sample at the edge is the bar losing the lights for a moment;
         * held for a while, the player is pointing off the screen */
        if (g->edge_since == 0) g->edge_since = now_ms ? now_ms : 1;
        g->edge_n++;
        if (now_ms - g->edge_since >= LIGHTGUN_EDGE_MS) g->offscreen = 1;
        if (g->edge_n < 2) return;
    } else {
        g->edge_since = 0;
        g->edge_n = 0;
        g->offscreen = 0;
    }
    /* only one direction stuck at its edge (the bar often pins Y at the bottom
     * while X still moves): keep the last good value for that direction */
    if (g->have) {
        int ex = x <= 0 || x >= LIGHTGUN_MAX_X, ey = y <= 0 || y >= LIGHTGUN_MAX_Y;
        if (ex && !ey) x = g->x;
        else if (ey && !ex) y = g->y;
    }
    if (!g->have) {
        accept(g, x, y);
        return;
    }
    if (dist(x, y, g->x, g->y) > LIGHTGUN_JUMP) {
        /* a big jump: only believe it when the next sample lands near it too */
        if (g->pend && dist(x, y, g->pend_x, g->pend_y) < LIGHTGUN_JUMP / 3) {
            accept(g, x, y);
        } else {
            g->pend = 1; g->pend_x = x; g->pend_y = y;
        }
        return;
    }
    accept(g, x, y);
}

int lightgun_mouse_report(lightgun_t *g, const uint8_t *r, size_t n, long now_ms)
{
    if (n >= 7 && r[0] == 0x01) {
        g->mouse_buttons = r[1] & 0x1f;
        int x = r[2] | (r[3] << 8);
        int y = r[4] | (r[5] << 8);
        take_aim(g, x, y, now_ms);
        return 1;
    }
    if (n >= 3 && r[0] == 0x02) {
        uint16_t m = (uint16_t)(r[1] | (r[2] << 8));
        if (m != g->media) {
            g->media_since = now_ms;
            g->media_eaten = 0;
        }
        g->media = m;
        return 1;
    }
    return 0;
}

int lightgun_kbd_report(lightgun_t *g, const uint8_t *r, size_t n)
{
    if (n < 8) return 0;
    if (g->mods != r[0] || memcmp(g->keys, r + 2, 6) != 0) g->keys_changed = 1;
    g->mods = r[0];
    memcpy(g->keys, r + 2, 6);
    return 1;
}

static int key_held(const lightgun_t *g, uint8_t usage)
{
    for (int i = 0; i < 6; i++)
        if (g->keys[i] == usage) return 1;
    return 0;
}

void lightgun_state(lightgun_t *g, pad_state_t *st, long now_ms)
{
    pad_state_neutral(st);
    uint32_t b = 0;
    /* 1 held together with + or - (in either order): switch tilt <-> stick aiming.
     * That + / - press is not passed on. */
    int both = key_held(g, 0x29) && (g->media == 0xe9 || g->media == 0xea);
    if (both && !g->toggle_latch) {
        g->stick_mode = (g->stick_mode + 1) % 3;          /* tilt -> stick -> follow -> tilt */
        g->mode_changed = 1;
        g->ex = g->ey = 0.5f; g->sx = g->sy = 0; g->follow_t = 0;
        g->media_eaten = 1;
    }
    g->toggle_latch = both;
    int stick = g->stick_mode;
    if (g->mouse_buttons & 0x01) {                        /* B, the trigger: fire */
        if (stick) b |= PAD_BTN_CROSS;                    /* RetroArch: B = Cross = MAME button 1 */
        else st->r2 = 255;
    }
    if (g->mouse_buttons & 0x02) b |= stick ? PAD_BTN_CIRCLE : PAD_BTN_CROSS;  /* A */
    if (g->mouse_buttons & 0x04) b |= PAD_BTN_R3;
    int k1 = key_held(g, 0x29), k2 = key_held(g, 0x28);   /* 1 = Esc, 2 = Enter */
    if (k1 && k2) {                                       /* 1 + 2 together: re-centre the aim; */
        if (g->combo_since == 0) g->combo_since = now_ms ? now_ms : 1;
        if (now_ms - g->combo_since >= LIGHTGUN_PS_HOLD_MS) b |= PAD_BTN_PS;  /* held: PS button */
        else b |= PAD_BTN_R3;
    } else {
        g->combo_since = 0;
        if (k1) b |= stick ? PAD_BTN_SQUARE : PAD_BTN_CIRCLE;
        if (k2) b |= stick ? PAD_BTN_TRIANGLE : PAD_BTN_SQUARE;
    }
    if (g->mods & 0x88) b |= PAD_BTN_PS;                  /* Windows key: Home on the Wii Remote */
    int up = key_held(g, 0x52), down = key_held(g, 0x51);
    int minus_held = g->media == 0xea;
    if (g->stick_mode == 2 && (k1 || minus_held) && !k2 && (up || down)) {
        /* follow mode: 1 or - held + D-pad up / down = faster / slower; not passed on */
        if (minus_held) g->media_eaten = 1;
        if (!g->speed_latch) {
            g->follow_speed = clampf(g->follow_speed * (up ? 1.25f : 0.8f), 0.2f, 10.0f);
            g->speed_changed = 1;
        }
        g->speed_latch = 1;
        b &= ~PAD_BTN_SQUARE;
        up = down = 0;
    } else {
        g->speed_latch = 0;
    }
    if (up) b |= PAD_DPAD_UP;
    if (down) b |= PAD_DPAD_DOWN;
    if (key_held(g, 0x50)) b |= PAD_DPAD_LEFT;
    if (key_held(g, 0x4f)) b |= PAD_DPAD_RIGHT;
    if (g->media == 0xe9 && !g->media_eaten) {            /* +: Options; held, the PS button */
        if (now_ms - g->media_since >= LIGHTGUN_PS_HOLD_MS) b |= PAD_BTN_PS;
        else b |= PAD_BTN_OPTIONS;
    }
    if (g->media == 0xea && !g->media_eaten) b |= PAD_BTN_TOUCHPAD;  /* - (RetroArch: Select, coin) */
    st->buttons = b;

    float ax = g->fx / LIGHTGUN_MAX_X * 2.0f - 1.0f;
    float ay = g->fy / LIGHTGUN_MAX_Y * 2.0f - 1.0f;
    if (stick == 2) {
        float dt = g->follow_t ? (float)(now_ms - g->follow_t) / 1000.0f : 0.0f;
        g->follow_t = now_ms ? now_ms : 1;
        dt = clampf(dt, 0.0f, 0.05f);
        float tx = clampf(g->fx / LIGHTGUN_MAX_X, 0.0f, 1.0f), ty = clampf(g->fy / LIGHTGUN_MAX_Y, 0.0f, 1.0f);
        float ox = follow_axis(tx, &g->ex, &g->sx, g->follow_speed, dt, &g->edge_left_x);
        float oy = follow_axis(ty, &g->ey, &g->sy, g->follow_speed, dt, &g->edge_left_y);
        if (!g->have || g->offscreen) {
            /* not pointing at the screen (Wii Remote put down): leave the stick alone */
            ox = oy = 0; g->sx = g->sy = 0;
        }
        st->lx = (uint8_t)clampf(128.0f + ox * 127.5f, 0.0f, 255.0f);
        st->ly = (uint8_t)clampf(128.0f + oy * 127.5f, 0.0f, 255.0f);
        st->has_aim = 0;
        return;
    }
    if (stick) {
        /* the aim is where the left stick is held: centre = middle of the picture */
        if (g->offscreen) ax = ax < 0 ? -1.0f : 1.0f;
        float sx = 128.0f + ax * 127.5f, sy = 128.0f + ay * 127.5f;
        st->lx = (uint8_t)(sx < 0 ? 0 : sx > 255 ? 255 : sx);
        st->ly = (uint8_t)(sy < 0 ? 0 : sy > 255 ? 255 : sy);
        st->has_aim = 0;
        return;
    }
    if (g->offscreen) ax = ax < 0 ? -1.5f : 1.5f;         /* past the edge: the game sees "off screen" */
    st->has_aim = 1;
    lightgun_aim_quat(ax, ay, st->aim_q);
}

/* ---- the tilt ---- */

static void qmul(const float a[4], const float b[4], float o[4])
{
    o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

/* Motion-sensor axes: x right, y up, z towards the player; the pad points along -z.
 * Turning right is a negative turn about y, pointing up a positive turn about x. */
void lightgun_aim_quat(float ax, float ay, float q[4])
{
    float yaw = -ax * LIGHTGUN_YAW_RANGE;
    float pitch = -ay * LIGHTGUN_PITCH_RANGE;
    float cy = cosf(yaw * 0.5f), sy = sinf(yaw * 0.5f);
    float cx = cosf(pitch * 0.5f), sx = sinf(pitch * 0.5f);
    q[0] = cy * sx;
    q[1] = sy * cx;
    q[2] = -sy * sx;
    q[3] = cy * cx;
}

void lightgun_quat_aim(const float q[4], float *ax, float *ay)
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float vx = -(2.0f * (x * z + w * y));
    float vy = -(2.0f * (y * z - w * x));
    float vz = -(1.0f - 2.0f * (x * x + y * y));
    float yaw = atan2f(vx, -vz);
    float pitch = asinf(vy < -1.0f ? -1.0f : vy > 1.0f ? 1.0f : vy);
    *ax = yaw / LIGHTGUN_YAW_RANGE;
    *ay = -pitch / LIGHTGUN_PITCH_RANGE;
}

void lightgun_fill_motion(PadData *d, const float q[4], float prev[4], float dt, int write_orient)
{
    /* turning speed, in the pad's own axes: the rotation from prev to q */
    float inv[4] = {-prev[0], -prev[1], -prev[2], prev[3]}, r[4];
    qmul(inv, q, r);
    if (r[3] < 0) { r[0] = -r[0]; r[1] = -r[1]; r[2] = -r[2]; r[3] = -r[3]; }
    float s = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    float wx = 0, wy = 0, wz = 0;
    if (dt > 0.0005f && s > 1e-7f) {
        float angle = 2.0f * atan2f(s, r[3]);
        float k = angle / (s * dt);
        wx = r[0] * k; wy = r[1] * k; wz = r[2] * k;
    }
    d->angvel_x = wx;
    d->angvel_y = wy;
    d->angvel_z = wz;

    /* gravity as the pad feels it: OmniPad's level pad reads +1 g on z */
    float c[4] = {-q[0], -q[1], -q[2], q[3]}, up[4] = {0, 0, 1, 0}, t[4], v[4];
    qmul(c, up, t);
    qmul(t, q, v);
    d->accel_x = v[0];
    d->accel_y = v[1];
    d->accel_z = v[2];

    if (write_orient) {
        d->orient_x = q[0];
        d->orient_y = q[1];
        d->orient_z = q[2];
        d->orient_w = q[3];
    }
    memcpy(prev, q, sizeof(float) * 4);
}
