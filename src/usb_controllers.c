#include "usb_controllers.h"
#include "pad_types.h"
#include "log.h"
#include "util.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>

#ifdef __PROSPERO__
#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>
#include <dev/usb/usb_endian.h>
#endif

usb_controller_type_t usb_identify_controller(uint16_t vid, uint16_t pid, const char **name_out)
{
    /* Nintendo Switch controllers */
    if (vid == 0x057e) {
        if (pid == 0x2009) {
            if (name_out) *name_out = "Nintendo Switch Pro (USB)";
            return CTRL_NINTENDO_SWITCH_PRO;
        }
        if (pid == 0x2017 || pid == 0x2019 || pid == 0x201a) {
            if (name_out) *name_out = "Nintendo NSO Controller (USB)";
            return CTRL_NINTENDO_SWITCH_PRO;
        }
    }

    /* Thrustmaster T598 direct-drive wheel (PC mode) */
    if (vid == 0x044f && pid == 0xb696) {
        if (name_out) *name_out = "Thrustmaster T598 Wheel";
        return CTRL_THRUSTMASTER_T598;
    }

    /* Mayflash DolphinBar in mode 2 (Wii Remote as an absolute mouse + keys) */
    if (vid == 0x0079 && pid == 0x1802) {
        if (name_out) *name_out = "Mayflash DolphinBar (Wii Remote light gun)";
        return CTRL_MAYFLASH_BAR;
    }

    /* Sony DualShock 4 */
    if (vid == 0x054c) {
        if (pid == 0x05c4 || pid == 0x09cc || pid == 0x0ba0) {
            if (name_out) *name_out = "Sony DualShock 4 (USB)";
            return CTRL_SONY_DS4;
        }
        if (pid == 0x0268) {
            if (name_out) *name_out = "Sony DualShock 3 (USB)";
            return CTRL_SONY_DS3;
        }
    }

    /* Xbox / XInput controllers */
    if (vid == 0x045e) {
        if (pid == 0x028e) {
            if (name_out) *name_out = "Xbox 360 / Machenike (XInput)";
            return CTRL_XBOX_XINPUT;
        }
        if (pid == 0x02d1 || pid == 0x02dd ||
            pid == 0x02e3 || pid == 0x02ea || pid == 0x0b00 ||
            pid == 0x0b05 || pid == 0x0b12 || pid == 0x0b13) {
            if (name_out) *name_out = "Xbox Controller (USB/XInput)";
            return CTRL_XBOX_XINPUT;
        }
    }

    /* Machenike, ShanWan & Thunderobot native VIDs (Wired USB-C, Dongle & PC modes) */
    if (vid == 0x2345 || vid == 0x2563 || vid == 0x2f24 || vid == 0x20bc || vid == 0x3537 || vid == 0x0e8f) {
        if (name_out) *name_out = "MACHENIKE G5 Pro / ShanWan Pad";
        return CTRL_XBOX_XINPUT;
    }

    /* ShanWan / Machenike 2.4G wireless dongle receiver */
    if (vid == 0x1a34 && pid == 0xf517) {
        if (name_out) *name_out = "Machenike 2.4G Wireless Dongle";
        return CTRL_XBOX_XINPUT;
    }
    if (vid == 0x1a34) {
        if (name_out) *name_out = "ShanWan Gamepad";
        return CTRL_XBOX_XINPUT;
    }

    /* 8BitDo adapters & controllers */
    if (vid == 0x2dc8) {
        if (pid == 0x310a || pid == 0x310b || pid == 0x2100 || pid == 0x3012) {
            if (name_out) *name_out = "8BitDo Adapter/Pad (USB)";
            return CTRL_8BITDO_ADAPTER;
        }
    }

    /* Generic PC/HID Gamepad known VIDs (DragonRise, Betop, Retro-Bit, Mayflash, etc.) */
    if (vid == 0x0079 || vid == 0x0810 || vid == 0x11ff || vid == 0x12bd ||
        vid == 0x20d6 || vid == 0x24c6 || vid == 0x146b || vid == 0x0738 ||
        vid == 0x1038 || vid == 0x1532) {
        if (name_out) *name_out = "Generic USB HID Gamepad";
        return CTRL_GENERIC_HID;
    }

    /* Isolate non-gamepad devices (USB flash drives, SSDs, keyboards, webcams) */
    if (name_out) *name_out = "Unknown / Non-Gamepad USB Device";
    return CTRL_UNKNOWN;
}

int usb_init_controller_handshake(int fd, usb_controller_type_t type)
{
    (void)type;
    if (fd < 0) return -1;

#ifdef __PROSPERO__
    struct usb_ctl_request req;

    if (type == CTRL_NINTENDO_SWITCH_PRO) {
        /* Switch Pro handshake 1: 0x80 0x02 0x01 */
        uint8_t hs1[] = { 0x80, 0x02 };
        memset(&req, 0, sizeof(req));
        req.ucr_request.bmRequestType = 0x21; /* Class, Interface */
        req.ucr_request.bRequest = 0x09;      /* SET_REPORT */
        USETW(req.ucr_request.wValue, 0x0101);
        USETW(req.ucr_request.wLength, sizeof(hs1));
        req.ucr_data = hs1;
        ioctl(fd, USB_DO_REQUEST, &req);
        usleep(20000);

        /* Handshake 2: 0x80 0x04 */
        uint8_t hs2[] = { 0x80, 0x04 };
        USETW(req.ucr_request.wLength, sizeof(hs2));
        req.ucr_data = hs2;
        ioctl(fd, USB_DO_REQUEST, &req);
        usleep(20000);

        /* Handshake 3: Enable standard 60Hz full reporting (subcommand 0x03 0x30) */
        uint8_t hs3[] = { 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x30 };
        USETW(req.ucr_request.wLength, sizeof(hs3));
        req.ucr_data = hs3;
        ioctl(fd, USB_DO_REQUEST, &req);
        log_line("usb_ctrl: Switch Pro handshake completed");
        return 0;
    }
    else if (type == CTRL_SONY_DS3) {
        /* DualShock 3 magic initialization report */
        uint8_t ds3_init[] = { 0x42, 0x03, 0x00, 0x00 };
        memset(&req, 0, sizeof(req));
        req.ucr_request.bmRequestType = 0x21;
        req.ucr_request.bRequest = 0x09;
        USETW(req.ucr_request.wValue, 0x03f4);
        USETW(req.ucr_request.wLength, sizeof(ds3_init));
        req.ucr_data = ds3_init;
        ioctl(fd, USB_DO_REQUEST, &req);
        log_line("usb_ctrl: DualShock 3 magic initialization sent");
        return 0;
    }
    else if (type == CTRL_XBOX_XINPUT) {
        /* Handshake 1: ShanWan / Machenike / Clone wake-up control transfer.
         * Many third-party 2.4G dongles (045e:028e clones) boot into dormant mode
         * and will not emit input until this control transfer is dispatched. */
        uint8_t dummy[32];
        memset(&req, 0, sizeof(req));
        req.ucr_request.bmRequestType = 0xc1; /* Device to host, vendor, interface */
        req.ucr_request.bRequest = 0x01;
        USETW(req.ucr_request.wValue, 0x0100);
        USETW(req.ucr_request.wIndex, 0x0000);
        USETW(req.ucr_request.wLength, 0x0014);
        req.ucr_data = dummy;
        int r1 = ioctl(fd, USB_DO_REQUEST, &req);
        usleep(20000);

        /* Handshake 2: Xbox 360 Player 1 LED initialization */
        uint8_t x360_led[] = { 0x01, 0x03, 0x02 };
        memset(&req, 0, sizeof(req));
        req.ucr_request.bmRequestType = 0x21; /* Host to device, class, interface */
        req.ucr_request.bRequest = 0x09;      /* SET_REPORT */
        USETW(req.ucr_request.wValue, 0x0200);
        USETW(req.ucr_request.wIndex, 0x0000);
        USETW(req.ucr_request.wLength, sizeof(x360_led));
        req.ucr_data = x360_led;
        int r2 = ioctl(fd, USB_DO_REQUEST, &req);
        log_line("usb_ctrl: XInput wake-up sent (r1=%d, r2=%d)", r1, r2);
        return 0;
    }
#endif
    return 0;
}

uint8_t axis16_to_u8(int16_t val, int invert_y)
{
    if (val == 0) return 128;
    int v = ((int)val + 32768) >> 8;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return (uint8_t)(invert_y ? (255 - v) : v);
}

int usb_parse_input_report(usb_controller_type_t type, const uint8_t *data, size_t len, pad_state_t *st)
{
    if (!data || len == 0 || !st) return 0;
    pad_state_neutral(st);

    switch (type) {
    case CTRL_NINTENDO_SWITCH_PRO: {
        /* 64-byte or standard Switch Pro input report */
        if (len < 12) return 0;
        uint8_t b1 = data[3];
        uint8_t b2 = data[4];
        uint8_t b3 = data[5];

        /* Face buttons */
        if (b1 & 0x01) st->buttons |= PAD_BTN_CROSS;    /* Switch B -> Cross */
        if (b1 & 0x02) st->buttons |= PAD_BTN_CIRCLE;   /* Switch A -> Circle */
        if (b1 & 0x04) st->buttons |= PAD_BTN_SQUARE;   /* Switch Y -> Square */
        if (b1 & 0x08) st->buttons |= PAD_BTN_TRIANGLE; /* Switch X -> Triangle */
        if (b1 & 0x40) st->buttons |= PAD_BTN_L1;
        if (b1 & 0x80) { st->buttons |= PAD_BTN_L2; st->l2 = 255; }

        if (b2 & 0x01) st->buttons |= PAD_BTN_OPTIONS;  /* Plus -> Options */
        if (b2 & 0x02) st->buttons |= PAD_BTN_SHARE;    /* Minus -> Share */
        if (b2 & 0x04) st->buttons |= PAD_BTN_R3;
        if (b2 & 0x08) st->buttons |= PAD_BTN_L3;
        if (b2 & 0x10) st->buttons |= PAD_BTN_PS;       /* Home -> PS */
        if (b2 & 0x20) st->buttons |= PAD_BTN_TOUCHPAD; /* Capture -> Touchpad */
        if (b2 & 0x40) st->buttons |= PAD_BTN_R1;
        if (b2 & 0x80) { st->buttons |= PAD_BTN_R2; st->r2 = 255; }

        /* D-Pad */
        if (b3 & 0x01) st->buttons |= PAD_DPAD_DOWN;
        if (b3 & 0x02) st->buttons |= PAD_DPAD_UP;
        if (b3 & 0x04) st->buttons |= PAD_DPAD_RIGHT;
        if (b3 & 0x08) st->buttons |= PAD_DPAD_LEFT;

        /* Analog Sticks (12-bit packed in Switch Pro) */
        uint16_t raw_lx = (uint16_t)(data[6] | ((data[7] & 0x0F) << 8));
        uint16_t raw_ly = (uint16_t)((data[7] >> 4) | (data[8] << 4));
        uint16_t raw_rx = (uint16_t)(data[9] | ((data[10] & 0x0F) << 8));
        uint16_t raw_ry = (uint16_t)((data[10] >> 4) | (data[11] << 4));

        uint8_t ly_u8 = (uint8_t)(raw_ly >> 4);
        uint8_t ry_u8 = (uint8_t)(raw_ry >> 4);
        st->lx = (uint8_t)(raw_lx >> 4);
        st->ly = (ly_u8 == 128) ? 128 : (uint8_t)(255 - ly_u8);
        st->rx = (uint8_t)(raw_rx >> 4);
        st->ry = (ry_u8 == 128) ? 128 : (uint8_t)(255 - ry_u8);
        return 1;
    }

    case CTRL_SONY_DS4: {
        /* Standard DS4 USB report: report ID 0x01, sticks at offsets 1..4 */
        int offset = (data[0] == 0x01) ? 1 : 0;
        if (len < (size_t)(offset + 9)) return 0;

        st->lx = data[offset + 0];
        st->ly = data[offset + 1];
        st->rx = data[offset + 2];
        st->ry = data[offset + 3];

        uint8_t dpad = data[offset + 4] & 0x0F;
        switch (dpad) {
        case 0: st->buttons |= PAD_DPAD_UP; break;
        case 1: st->buttons |= PAD_DPAD_UP | PAD_DPAD_RIGHT; break;
        case 2: st->buttons |= PAD_DPAD_RIGHT; break;
        case 3: st->buttons |= PAD_DPAD_DOWN | PAD_DPAD_RIGHT; break;
        case 4: st->buttons |= PAD_DPAD_DOWN; break;
        case 5: st->buttons |= PAD_DPAD_DOWN | PAD_DPAD_LEFT; break;
        case 6: st->buttons |= PAD_DPAD_LEFT; break;
        case 7: st->buttons |= PAD_DPAD_UP | PAD_DPAD_LEFT; break;
        default: break;
        }

        uint8_t b1 = data[offset + 4];
        if (b1 & 0x10) st->buttons |= PAD_BTN_SQUARE;
        if (b1 & 0x20) st->buttons |= PAD_BTN_CROSS;
        if (b1 & 0x40) st->buttons |= PAD_BTN_CIRCLE;
        if (b1 & 0x80) st->buttons |= PAD_BTN_TRIANGLE;

        uint8_t b2 = data[offset + 5];
        if (b2 & 0x01) st->buttons |= PAD_BTN_L1;
        if (b2 & 0x02) st->buttons |= PAD_BTN_R1;
        if (b2 & 0x04) st->buttons |= PAD_BTN_L2;
        if (b2 & 0x08) st->buttons |= PAD_BTN_R2;
        if (b2 & 0x10) st->buttons |= PAD_BTN_SHARE;
        if (b2 & 0x20) st->buttons |= PAD_BTN_OPTIONS;
        if (b2 & 0x40) st->buttons |= PAD_BTN_L3;
        if (b2 & 0x80) st->buttons |= PAD_BTN_R3;

        uint8_t b3 = data[offset + 6];
        if (b3 & 0x01) st->buttons |= PAD_BTN_PS;
        if (b3 & 0x02) st->buttons |= PAD_BTN_TOUCHPAD;

        st->l2 = data[offset + 7];
        st->r2 = data[offset + 8];
        return 1;
    }

    case CTRL_XBOX_XINPUT:
    case CTRL_8BITDO_ADAPTER: {
        /* 1. Xbox One GIP Controller Input Report */
        if (data[0] == 0x20 && len >= 18) {
            uint16_t btn = (uint16_t)(data[4] | ((uint16_t)data[5] << 8));
            btn &= (uint16_t)~0x0002u; /* Bit 2 is GIP keep-alive flag */

            if (btn & 0x0004) st->buttons |= PAD_BTN_OPTIONS;  /* Menu / Start */
            if (btn & 0x0008) st->buttons |= PAD_BTN_SHARE;    /* View / Back */
            if (btn & 0x0010) st->buttons |= PAD_BTN_CROSS;    /* A -> Cross */
            if (btn & 0x0020) st->buttons |= PAD_BTN_CIRCLE;   /* B -> Circle */
            if (btn & 0x0040) st->buttons |= PAD_BTN_SQUARE;   /* X -> Square */
            if (btn & 0x0080) st->buttons |= PAD_BTN_TRIANGLE; /* Y -> Triangle */
            if (btn & 0x0100) st->buttons |= PAD_DPAD_UP;
            if (btn & 0x0200) st->buttons |= PAD_DPAD_DOWN;
            if (btn & 0x0400) st->buttons |= PAD_DPAD_LEFT;
            if (btn & 0x0800) st->buttons |= PAD_DPAD_RIGHT;
            if (btn & 0x1000) st->buttons |= PAD_BTN_L1;
            if (btn & 0x2000) st->buttons |= PAD_BTN_R1;
            if (btn & 0x4000) st->buttons |= PAD_BTN_L3;
            if (btn & 0x8000) st->buttons |= PAD_BTN_R3;

            /* 16-bit analog triggers (0-1023) */
            uint16_t trig_l = (uint16_t)(data[6] | ((uint16_t)data[7] << 8));
            uint16_t trig_r = (uint16_t)(data[8] | ((uint16_t)data[9] << 8));
            st->l2 = (uint8_t)(trig_l > 1023 ? 255 : (trig_l >> 2));
            st->r2 = (uint8_t)(trig_r > 1023 ? 255 : (trig_r >> 2));
            if (st->l2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) st->buttons |= PAD_BTN_L2;
            if (st->r2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) st->buttons |= PAD_BTN_R2;

            /* 16-bit signed joysticks -> 8-bit unsigned coordinates */
            int16_t sx = (int16_t)(data[10] | ((uint16_t)data[11] << 8));
            int16_t sy = (int16_t)(data[12] | ((uint16_t)data[13] << 8));
            int16_t rx = (int16_t)(data[14] | ((uint16_t)data[15] << 8));
            int16_t ry = (int16_t)(data[16] | ((uint16_t)data[17] << 8));

            st->lx = axis16_to_u8(sx, 0);
            st->ly = axis16_to_u8(sy, 1);
            st->rx = axis16_to_u8(rx, 0);
            st->ry = axis16_to_u8(ry, 1);
            return 1;
        }

        /* 2. Xbox One GIP Guide (PS) Button Packet */
        if (data[0] == 0x07 && len >= 5) {
            if ((len >= 6 && data[4] == 0x5b && (data[5] & 0x01)) || (data[4] & 0x03)) {
                st->buttons |= PAD_BTN_PS;
                return 1;
            }
            return 0;
        }

        /* 3. Standard Wired Xbox 360 / Wireless Receiver / Generic XInput */
        int off = -1;
        if (len >= 14 && data[0] == 0x00) {
            /* Any Xbox 360 packet starting with 0x00 has button data at offset 2.
             * Byte 1 is packet length (0x14 for official, but clones may report 0x00 or variable). */
            off = 2;
        } else if (len >= 18 && (data[1] & 0x01) && (data[0] == 0x00 || (data[0] & 0x08))) {
            off = 4; /* Wireless receiver */
        }

        if (off < 0 || len < (size_t)(off + 12)) {
            /* Fallback to generic HID parser if XInput header did not match */
            return usb_parse_input_report(CTRL_GENERIC_HID, data, len, st);
        }

        uint16_t btn = (uint16_t)(data[off + 0] | ((uint16_t)data[off + 1] << 8));

        if (btn & 0x0001) st->buttons |= PAD_DPAD_UP;
        if (btn & 0x0002) st->buttons |= PAD_DPAD_DOWN;
        if (btn & 0x0004) st->buttons |= PAD_DPAD_LEFT;
        if (btn & 0x0008) st->buttons |= PAD_DPAD_RIGHT;
        if (btn & 0x0010) st->buttons |= PAD_BTN_OPTIONS; /* Start -> Options */
        if (btn & 0x0020) st->buttons |= PAD_BTN_SHARE;   /* Back -> Share */
        if (btn & 0x0040) st->buttons |= PAD_BTN_L3;
        if (btn & 0x0080) st->buttons |= PAD_BTN_R3;
        if (btn & 0x0100) st->buttons |= PAD_BTN_L1;
        if (btn & 0x0200) st->buttons |= PAD_BTN_R1;
        if (btn & 0x0400) st->buttons |= PAD_BTN_PS;       /* Guide -> PS */
        if (btn & 0x1000) st->buttons |= PAD_BTN_CROSS;    /* A -> Cross */
        if (btn & 0x2000) st->buttons |= PAD_BTN_CIRCLE;   /* B -> Circle */
        if (btn & 0x4000) st->buttons |= PAD_BTN_SQUARE;   /* X -> Square */
        if (btn & 0x8000) st->buttons |= PAD_BTN_TRIANGLE; /* Y -> Triangle */

        /* Triggers: present at off+2 and off+3 */
        st->l2 = data[off + 2];
        st->r2 = data[off + 3];
        if (st->l2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) st->buttons |= PAD_BTN_L2;
        if (st->r2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) st->buttons |= PAD_BTN_R2;

        /* 16-bit signed sticks -> 8-bit unsigned */
        int16_t sx = (int16_t)(data[off + 4] | ((uint16_t)data[off + 5] << 8));
        int16_t sy = (int16_t)(data[off + 6] | ((uint16_t)data[off + 7] << 8));
        int16_t rx = (int16_t)(data[off + 8] | ((uint16_t)data[off + 9] << 8));
        int16_t ry = (int16_t)(data[off + 10] | ((uint16_t)data[off + 11] << 8));

        st->lx = axis16_to_u8(sx, 0);
        st->ly = axis16_to_u8(sy, 1);
        st->rx = axis16_to_u8(rx, 0);
        st->ry = axis16_to_u8(ry, 1);
        return 1;
    }

    case CTRL_THRUSTMASTER_T598: {
        /* T598 PC-mode input report 0x07 (64 bytes incl. report ID), layout taken
         * from the wheel's own HID descriptor and a live capture:
         *   d[0..1]  steering, 16-bit LE, 0 = full left, 0xFFFF = full right
         *   d[2..3]  brake,  10-bit, 1023 = released, 0 = fully pressed
         *   d[4..5]  gas,    10-bit, same direction as brake
         *   d[6..7]  clutch, 10-bit, same direction as brake
         *   d[14..17] buttons 1-26 (bit field), d[18] low nibble = d-pad hat (8 = none)
         * Other reports (0x02/0x03/0x14) are vendor/force-feedback data and are ignored. */
        if (len < 20 || data[0] != 0x07) return 0;
        const uint8_t *d = data + 1;

        /* Steering -> left stick X, with optional sensitivity boost */
        int steer = (int)(uint16_t)(d[0] | ((uint16_t)d[1] << 8)) - 32768;
        steer = steer * T598_STEER_GAIN_PCT / 100;
        if (steer < -32767) steer = -32767;
        if (steer > 32767) steer = 32767;

        /* Skip past the game's own stick deadzone */
        int mag = steer < 0 ? -steer : steer;
        /* Hysteresis: steering turns on past CENTER_DZ and only turns off again
         * below half of it, so a wheel resting/held near center by the force
         * feedback spring doesn't flick the stick left and right. (Single wheel.) */
        static int t598_steer_active = 0;
        if (t598_steer_active) {
            if (mag < T598_STEER_CENTER_DZ / 2) t598_steer_active = 0;
        } else if (mag > T598_STEER_CENTER_DZ) {
            t598_steer_active = 1;
        }
        if (!t598_steer_active) {
            steer = 0;
        } else {
            const int start = 32767 * T598_STEER_ANTIDEADZONE_PCT / 100;
            int over = mag > T598_STEER_CENTER_DZ ? mag - T598_STEER_CENTER_DZ : 0;
            mag = start + over * (32767 - start) / (32767 - T598_STEER_CENTER_DZ);
            steer = steer < 0 ? -mag : mag;
        }
        st->lx = (uint8_t)((steer + 32768) >> 8);

        /* Pedals: invert (1023 = released) and scale 0..1023 -> 0..255 */
        uint16_t brake = (uint16_t)(d[2] | ((uint16_t)d[3] << 8));
        uint16_t gas   = (uint16_t)(d[4] | ((uint16_t)d[5] << 8));
        if (brake > 1023) brake = 1023;
        if (gas > 1023) gas = 1023;
        uint8_t brake_u8 = (uint8_t)((1023 - brake) >> 2);
        uint8_t gas_u8   = (uint8_t)((1023 - gas) >> 2);
        if (brake_u8 < 4) brake_u8 = 0; /* small deadzone against pedal noise */
        if (gas_u8 < 4) gas_u8 = 0;
        st->l2 = brake_u8; /* brake pedal -> L2 */
        st->r2 = gas_u8;   /* gas pedal   -> R2 */

        uint8_t b0 = d[14], b1 = d[15], b2 = d[16];
        if (b0 & 0x01) st->buttons |= PAD_BTN_L1;       /* left paddle  */
        if (b0 & 0x02) st->buttons |= PAD_BTN_R1;       /* right paddle */
        if (b0 & 0x04) st->buttons |= PAD_BTN_TRIANGLE;
        if (b0 & 0x08) st->buttons |= PAD_BTN_SQUARE;
        if (b0 & 0x10) st->buttons |= PAD_BTN_CIRCLE;
        if (b0 & 0x20) st->buttons |= PAD_BTN_CROSS;
        if (b0 & 0x40) st->buttons |= PAD_BTN_SHARE;
        if (b0 & 0x80) st->buttons |= PAD_BTN_OPTIONS;

        if (b1 & 0x01) st->r2 = 255;                    /* wheel R2 button = full gas  */
        if (b1 & 0x02) st->l2 = 255;                    /* wheel L2 button = full brake */
        /* b1 & 0x04 = "+" button, b1 & 0x20 = "S" button: not mapped */
        if (b1 & 0x10) st->buttons |= PAD_BTN_PS;
        if (b1 & 0x40) st->buttons |= PAD_BTN_TOUCHPAD; /* "P" button */

        if (b2 & 0x20) st->buttons |= PAD_BTN_L3;
        if (b2 & 0x40) st->buttons |= PAD_BTN_R3;

        switch (d[18] & 0x0F) {
        case 0: st->buttons |= PAD_DPAD_UP; break;
        case 1: st->buttons |= PAD_DPAD_UP | PAD_DPAD_RIGHT; break;
        case 2: st->buttons |= PAD_DPAD_RIGHT; break;
        case 3: st->buttons |= PAD_DPAD_DOWN | PAD_DPAD_RIGHT; break;
        case 4: st->buttons |= PAD_DPAD_DOWN; break;
        case 5: st->buttons |= PAD_DPAD_DOWN | PAD_DPAD_LEFT; break;
        case 6: st->buttons |= PAD_DPAD_LEFT; break;
        case 7: st->buttons |= PAD_DPAD_UP | PAD_DPAD_LEFT; break;
        default: break;
        }
        return 1;
    }

    case CTRL_SONY_DS3: {
        /* DualShock 3 standard HID report */
        if (len < 10) return 0;
        uint8_t b1 = data[2];
        uint8_t b2 = data[3];

        if (b1 & 0x01) st->buttons |= PAD_BTN_SHARE;   /* Select */
        if (b1 & 0x02) st->buttons |= PAD_BTN_L3;
        if (b1 & 0x04) st->buttons |= PAD_BTN_R3;
        if (b1 & 0x08) st->buttons |= PAD_BTN_OPTIONS; /* Start */
        if (b1 & 0x10) st->buttons |= PAD_DPAD_UP;
        if (b1 & 0x20) st->buttons |= PAD_DPAD_RIGHT;
        if (b1 & 0x40) st->buttons |= PAD_DPAD_DOWN;
        if (b1 & 0x80) st->buttons |= PAD_DPAD_LEFT;

        if (b2 & 0x01) { st->buttons |= PAD_BTN_L2; st->l2 = 255; }
        if (b2 & 0x02) { st->buttons |= PAD_BTN_R2; st->r2 = 255; }
        if (b2 & 0x04) st->buttons |= PAD_BTN_L1;
        if (b2 & 0x08) st->buttons |= PAD_BTN_R1;
        if (b2 & 0x10) st->buttons |= PAD_BTN_TRIANGLE;
        if (b2 & 0x20) st->buttons |= PAD_BTN_CIRCLE;
        if (b2 & 0x40) st->buttons |= PAD_BTN_CROSS;
        if (b2 & 0x80) st->buttons |= PAD_BTN_SQUARE;

        if (len > 4 && (data[4] & 0x01)) st->buttons |= PAD_BTN_PS;

        if (len >= 10) {
            st->lx = data[6];
            st->ly = data[7];
            st->rx = data[8];
            st->ry = data[9];
        }
        return 1;
    }

    default: {
        /* Robust generic HID gamepad fallback */
        int off = (len >= 7 && data[0] <= 0x04) ? 1 : 0;
        if (len >= (size_t)(off + 5)) {
            st->lx = data[off + 0];
            st->ly = data[off + 1];
            st->rx = (len >= (size_t)(off + 4)) ? data[off + 2] : 128;
            st->ry = (len >= (size_t)(off + 4)) ? data[off + 3] : 128;

            uint8_t hat = data[off + 4] & 0x0F;
            switch (hat) {
            case 0: st->buttons |= PAD_DPAD_UP; break;
            case 1: st->buttons |= PAD_DPAD_UP | PAD_DPAD_RIGHT; break;
            case 2: st->buttons |= PAD_DPAD_RIGHT; break;
            case 3: st->buttons |= PAD_DPAD_DOWN | PAD_DPAD_RIGHT; break;
            case 4: st->buttons |= PAD_DPAD_DOWN; break;
            case 5: st->buttons |= PAD_DPAD_DOWN | PAD_DPAD_LEFT; break;
            case 6: st->buttons |= PAD_DPAD_LEFT; break;
            case 7: st->buttons |= PAD_DPAD_UP | PAD_DPAD_LEFT; break;
            default: break;
            }

            if (len >= (size_t)(off + 6)) {
                uint16_t b = (uint16_t)(data[off + 4] >> 4) | ((uint16_t)data[off + 5] << 4);
                if (len >= (size_t)(off + 7)) {
                    b |= ((uint16_t)data[off + 6] << 12);
                }
                if (b & 0x01) st->buttons |= PAD_BTN_CROSS;
                if (b & 0x02) st->buttons |= PAD_BTN_CIRCLE;
                if (b & 0x04) st->buttons |= PAD_BTN_SQUARE;
                if (b & 0x08) st->buttons |= PAD_BTN_TRIANGLE;
                if (b & 0x10) st->buttons |= PAD_BTN_L1;
                if (b & 0x20) st->buttons |= PAD_BTN_R1;
                if (b & 0x40) { st->buttons |= PAD_BTN_L2; st->l2 = 255; }
                if (b & 0x80) { st->buttons |= PAD_BTN_R2; st->r2 = 255; }
                if (b & 0x0100) st->buttons |= PAD_BTN_SHARE;   /* Select / Back */
                if (b & 0x0200) st->buttons |= PAD_BTN_OPTIONS; /* Start */
                if (b & 0x0400) st->buttons |= PAD_BTN_L3;
                if (b & 0x0800) st->buttons |= PAD_BTN_R3;
                if (b & 0x1000) st->buttons |= PAD_BTN_PS;      /* Home / Guide */
            }
            return 1;
        }
        break;
    }
        break;
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * Thrustmaster T598 force feedback (PC mode speaks the T248 protocol).
 * Packet formats ported from hid-tmff2 by Kimplul (GPL-2.0-or-later):
 * src/tmt248/hid-tmt248.c and src/tmt300rs/hid-tmt300rs.c.
 *
 * Setup packets are raw 64-byte interrupt OUT transfers. Every other command
 * is HID output report 0x60 followed by a 63-byte payload (64 bytes on the wire).
 * ------------------------------------------------------------------------- */

#define T598_REPORT_ID      0x60
#define T598_SPRING_SAT_MAX 0x6aa6 /* spring saturation ceiling used by hid-tmff2 */

static void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xff);
    p[1] = (uint8_t)(v >> 8);
}

static int clamp_pct(int v)
{
    return v < 0 ? 0 : (v > 100 ? 100 : v);
}

/* Write a report-0x60 command. `payload` is the hid-tmff2 send_buffer content. */
static int t598_cmd(uint8_t out[64], const uint8_t *payload, size_t n)
{
    memset(out, 0, 64);
    out[0] = T598_REPORT_ID;
    memcpy(out + 1, payload, n);
    return 64;
}

/* Condition effect upload (t300rs_upload_condition), infinite length.
 * type 0x06 = spring, 0x07 = damper/friction/inertia (hid-tmff2 condition types). */
#define T598_DAMPER_SAT_MAX 0x7ffc

static int t598_condition_upload(uint8_t out[64], uint8_t slot, uint8_t type, int coeff_pct, int sat_pct)
{
    uint8_t p[38];
    memset(p, 0, sizeof(p));
    uint16_t sat_max = type == 0x06 ? T598_SPRING_SAT_MAX : T598_DAMPER_SAT_MAX;
    int16_t coeff = (int16_t)(0x7fff * clamp_pct(coeff_pct) / 100);
    uint16_t sat = (uint16_t)(sat_max * clamp_pct(sat_pct) / 100);
    static const uint8_t condition_values[8] = { 0xfe, 0xff, 0xfe, 0xff, 0xfe, 0xff, 0xfe, 0xff };

    p[0] = 0x00;
    p[1] = (uint8_t)(slot + 1);        /* effect id + 1 */
    p[2] = 0x64;                       /* upload condition */
    put_le16(p + 3, (uint16_t)coeff);  /* right coefficient */
    put_le16(p + 5, (uint16_t)coeff);  /* left coefficient */
    put_le16(p + 7, 0);                /* right deadband */
    put_le16(p + 9, 0);                /* left deadband */
    put_le16(p + 11, sat);             /* right saturation (force cap) */
    put_le16(p + 13, sat);             /* left saturation */
    memcpy(p + 15, condition_values, sizeof(condition_values));
    put_le16(p + 23, sat_max);
    put_le16(p + 25, sat_max);
    p[27] = type;
    p[28] = 0x4f;                      /* timing start marker */
    put_le16(p + 29, 0xffff);          /* duration: infinite */
    put_le16(p + 33, 0);               /* delay */
    put_le16(p + 36, 0xffff);          /* timing end marker */
    return t598_cmd(out, p, sizeof(p));
}

static int t598_play(uint8_t out[64], uint8_t slot, int on)
{
    uint8_t c[6] = { 0x00, (uint8_t)(slot + 1), 0x89, (uint8_t)(on ? 0x41 : 0x00), 0x00, 0x00 };
    return t598_cmd(out, c, on ? 6 : 4);
}

#define T598_WAVE_SINE 0x03 /* FF_SINE (0x5a) - 0x57 */

/* Periodic effect upload (t300rs_upload_periodic), infinite length */
static int t598_periodic_upload(uint8_t out[64], uint8_t slot, uint16_t magnitude, uint16_t period_ms)
{
    uint8_t p[32];
    memset(p, 0, sizeof(p));
    p[1] = (uint8_t)(slot + 1);
    p[2] = 0x6b;
    put_le16(p + 3, magnitude);
    put_le16(p + 5, 0);            /* offset */
    put_le16(p + 7, 0);            /* phase */
    put_le16(p + 9, period_ms);
    put_le16(p + 11, 0x8000);      /* marker */
    /* [13..20] envelope: none */
    p[21] = T598_WAVE_SINE;
    p[22] = 0x4f;
    put_le16(p + 23, 0xffff);      /* duration: infinite */
    put_le16(p + 27, 0);           /* delay */
    put_le16(p + 30, 0xffff);
    return t598_cmd(out, p, sizeof(p));
}

int t598_ffb_rumble_update(uint8_t out[64], uint16_t magnitude, uint16_t period_ms)
{
    /* t300rs_update_periodic, slot 2 */
    uint8_t p[26];
    memset(p, 0, sizeof(p));
    if (magnitude > 0x7fff) magnitude = 0x7fff;
    p[1] = 0x03;                   /* slot 2 + 1 */
    p[2] = 0x6e;
    p[3] = 0x0f;
    put_le16(p + 4, magnitude);
    put_le16(p + 6, 0);            /* offset */
    put_le16(p + 8, 0);            /* phase */
    put_le16(p + 10, period_ms);
    /* [12..19] envelope: none */
    p[20] = T598_WAVE_SINE;
    p[21] = 0x45;
    put_le16(p + 22, 0xffff);      /* duration: infinite */
    put_le16(p + 24, 0);
    return t598_cmd(out, p, sizeof(p));
}

void t598_rumble_map(uint8_t large, uint8_t small, uint16_t *magnitude, uint16_t *period_ms)
{
    /* Large motor = deep rumble (slow wave), small motor = fine buzz (fast wave). */
    int big = (int)large * 0x7fff / 255 * clamp_pct(T598_FFB_RUMBLE_PCT) / 100;
    int fine = small ? 0x7fff * clamp_pct(T598_FFB_RUMBLE_PCT) / 100 * 2 / 3 : 0;
    if (big >= fine) {
        *magnitude = (uint16_t)big;
        *period_ms = 60;
    } else {
        *magnitude = (uint16_t)fine;
        *period_ms = 25;
    }
}

int t598_ffb_start_packet(int step, uint8_t out[64])
{
    /* T248 setup sequence (raw, no report ID) */
    static const uint8_t setup[7][5] = {
        { 0x42, 0x01 },
        { 0x0a, 0x04, 0x90, 0x03 },
        { 0x0a, 0x04, 0x00, 0x0c },
        { 0x0a, 0x04, 0x12, 0x10 },
        { 0x0a, 0x04, 0x00, 0x06 },
        { 0x0a, 0x04, 0x00, 0x0e },
        { 0x0a, 0x04, 0x00, 0x0e, 0x01 },
    };
    if (step < 0) return 0;
#if T598_FFB_SKIP_SETUP
    /* T598 only accepts FFB when the T248 setup packets are skipped (confirmed on PS5) */
    step += 7;
#endif
    if (step < 7) {
        memset(out, 0, 64);
        memcpy(out, setup[step], sizeof(setup[step]));
        return 64;
    }
    switch (step) {
    case 7: { static const uint8_t c[] = { 0x01, 0x04 }; return t598_cmd(out, c, sizeof(c)); } /* open */
    case 8: { static const uint8_t c[] = { 0x01, 0x05 }; return t598_cmd(out, c, sizeof(c)); } /* open */
    case 9: { /* overall gain */
        uint8_t c[2] = { 0x02, (uint8_t)(0xff * clamp_pct(T598_FFB_GAIN_PCT) / 100) };
        return t598_cmd(out, c, sizeof(c));
    }
    case 10: { /* rotation range (t300rs_set_range): keep the wheel at a known angle */
        if (T598_FFB_RANGE_DEG <= 0) return -1;
        int deg = T598_FFB_RANGE_DEG < 40 ? 40 : (T598_FFB_RANGE_DEG > 1080 ? 1080 : T598_FFB_RANGE_DEG);
        uint16_t v = (uint16_t)(deg * 0x3c);
        uint8_t c[4] = { 0x08, 0x11, (uint8_t)(v & 0xff), (uint8_t)(v >> 8) };
        return t598_cmd(out, c, sizeof(c));
    }
    case 11: /* centering spring, slot 0 */
        if (T598_FFB_SPRING_PCT <= 0) return -1;
        return t598_condition_upload(out, 0, 0x06, T598_FFB_SPRING_PCT, T598_FFB_MAX_PCT);
    case 12:
        if (T598_FFB_SPRING_PCT <= 0) return -1;
        return t598_play(out, 0, 1);
    case 13: /* damper, slot 1: resists fast movement so the wheel doesn't swing past center */
        if (T598_FFB_DAMPER_PCT <= 0) return -1;
        return t598_condition_upload(out, 1, 0x07, T598_FFB_DAMPER_PCT, 100);
    case 14:
        if (T598_FFB_DAMPER_PCT <= 0) return -1;
        return t598_play(out, 1, 1);
    case 17: /* rumble: periodic sine in slot 2, starts silent, driven by t598_ffb_rumble_update */
        if (T598_FFB_RUMBLE_PCT <= 0) return -1;
        return t598_periodic_upload(out, 2, 0, 50);
    case 18:
        if (T598_FFB_RUMBLE_PCT <= 0) return -1;
        return t598_play(out, 2, 1);
    case 15: { /* built-in autocenter: enable (t300rs_set_autocenter) */
        if (T598_FFB_AUTOCENTER_PCT <= 0) return -1;
        static const uint8_t c[] = { 0x08, 0x04, 0x01, 0x00 };
        return t598_cmd(out, c, sizeof(c));
    }
    case 16: { /* built-in autocenter: strength */
        if (T598_FFB_AUTOCENTER_PCT <= 0) return -1;
        uint16_t v = (uint16_t)(0xffff * clamp_pct(T598_FFB_AUTOCENTER_PCT) / 100);
        uint8_t c[4] = { 0x08, 0x03, (uint8_t)(v & 0xff), (uint8_t)(v >> 8) };
        return t598_cmd(out, c, sizeof(c));
    }
    default: return 0;
    }
}

int t598_ffb_stop_packet(int step, uint8_t out[64])
{
    switch (step) {
    case 0: return t598_play(out, 0, 0);                                                                   /* stop spring */
    case 1: return t598_play(out, 1, 0);                                                                   /* stop damper */
    case 2: return t598_play(out, 2, 0);                                                                   /* stop rumble */
    case 3: { static const uint8_t c[] = { 0x01, 0x05 }; return t598_cmd(out, c, sizeof(c)); }             /* close */
    case 4: { static const uint8_t c[] = { 0x01, 0x00 }; return t598_cmd(out, c, sizeof(c)); }             /* close */
    default: return 0;
    }
}
