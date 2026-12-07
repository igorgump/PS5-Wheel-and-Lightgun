#include "usb_hotplug.h"
#include "usb_controllers.h"
#include "lightgun.h"
#include "wheels.h"
#include "vib_bridge.h"
#include "ps5_vpad.h"
#include "log.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/time.h>

#ifdef __PROSPERO__
#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>
#include <dev/usb/usb_endian.h>
#include <dev/usb/usbdi.h>
#endif

typedef struct {
    int                   active;
    int                   slot;
    int                   fd;        /* /dev/ugenX.Y control device */
    char                  dev_path[32];
    uint16_t              vid, pid;
    usb_controller_type_t type;
    const char           *name;
    pad_conn_type_t       conn_type;
    pthread_t             thread;
    volatile int          stop_thread;

#ifdef __PROSPERO__
    struct usb_fs_endpoint endpoints[4];
    uint8_t               in_index;
    uint8_t               out_index;
    int                   has_out;
    int                   use_fs;
    void                 *fs_frame[4];
    uint32_t              fs_len[4];
    uint8_t               rx_buf[64];
    uint8_t               tx_buf[64];
#else
    int                   ep_fd[6];
#endif
} usb_slot_device_t;

typedef struct {
    usb_slot_device_t devices[MAX_SLOTS];
    long              last_scan_time;
    pthread_mutex_t   lock;
} usb_hotplug_state_t;

static usb_hotplug_state_t g_usb_hotplug;
static uint32_t s_last_seen[6][21] = {{0}};

#ifdef __PROSPERO__

static void find_usb_endpoints(int fd, usb_controller_type_t type, uint16_t vid, uint16_t pid, uint8_t *in_addr, uint8_t *out_addr)
{
    *in_addr = 0;
    *out_addr = 0;
    struct usb_gen_descriptor desc;
    uint8_t raw[512];
    memset(&desc, 0, sizeof(desc));
    memset(raw, 0, sizeof(raw));
    desc.ugd_data = raw;
    desc.ugd_maxlen = sizeof(raw);
    if (ioctl(fd, USB_GET_FULL_DESC, &desc) != 0) return;
    int len = desc.ugd_actlen;
    if (len <= 0 || len > (int)sizeof(raw)) len = (int)sizeof(raw);

    uint8_t ins[8], outs[8];
    int in_cnt = 0, out_cnt = 0;
    int offset = 0;
    while (offset + 2 <= len) {
        int entry = raw[offset];
        if (entry < 2 || offset + entry > len) break;
        uint8_t bDescriptorType = raw[offset + 1];
        if (bDescriptorType == 0x05 && entry >= 5) { /* Endpoint descriptor */
            uint8_t ep_addr = raw[offset + 2];
            uint8_t ep_attr = raw[offset + 3] & 0x03;
            if (ep_attr == 0x03 || ep_attr == 0x02) { /* Interrupt or Bulk */
                if ((ep_addr & 0x80) && in_cnt < 8) ins[in_cnt++] = ep_addr;
                else if (!(ep_addr & 0x80) && out_cnt < 8) outs[out_cnt++] = ep_addr;
            }
        }
        offset += entry;
    }

    int is_xbox_one = (type == CTRL_XBOX_XINPUT && vid == 0x045e && pid != 0x028e);

    if (is_xbox_one) {
        /* Only Xbox One / Series X|S (GIP) uses EP 0x82 IN and 0x02 OUT */
        for (int i = 0; i < in_cnt; i++) {
            if (ins[i] == 0x82) { *in_addr = 0x82; break; }
        }
        for (int i = 0; i < out_cnt; i++) {
            if (outs[i] == 0x02) { *out_addr = 0x02; break; }
        }
    } else {
        /* Xbox 360, Machenike G5 Pro, ShanWan, Switch, DS4, DS3 all use EP 0x81 IN */
        for (int i = 0; i < in_cnt; i++) {
            if (ins[i] == 0x81) { *in_addr = 0x81; break; }
        }
        for (int i = 0; i < out_cnt; i++) {
            if (outs[i] == 0x02) { *out_addr = 0x02; break; }
        }
        if (*out_addr == 0) {
            for (int i = 0; i < out_cnt; i++) {
                if (outs[i] == 0x01) { *out_addr = 0x01; break; }
            }
        }
    }

    if (*in_addr == 0 && in_cnt > 0) *in_addr = ins[0];
    if (*out_addr == 0 && out_cnt > 0) *out_addr = outs[0];
}

static int usb_fs_setup_device(usb_slot_device_t *sdev)
{
    int iface = 0;
    ioctl(sdev->fd, USB_CLAIM_INTERFACE, &iface);

    int config = 0;
    if (ioctl(sdev->fd, USB_GET_CONFIG, &config) == 0 && (config & 0xff) == 0xff) {
        config = 0;
        ioctl(sdev->fd, USB_SET_CONFIG, &config);
    }

    uint8_t in_addr = 0, out_addr = 0;
    find_usb_endpoints(sdev->fd, sdev->type, sdev->vid, sdev->pid, &in_addr, &out_addr);

    int is_xbox_one = (sdev->type == CTRL_XBOX_XINPUT && sdev->vid == 0x045e && sdev->pid != 0x028e);
    if (in_addr == 0) {
        in_addr = is_xbox_one ? 0x82 : 0x81;
    }
    if (out_addr == 0 && (sdev->type == CTRL_XBOX_XINPUT)) {
        out_addr = is_xbox_one ? 0x02 : 0x01;
    }

    struct usb_fs_init init;
    memset(sdev->endpoints, 0, sizeof(sdev->endpoints));
    memset(&init, 0, sizeof(init));
    init.pEndpoints = sdev->endpoints;
    init.ep_index_max = 2;

    if (ioctl(sdev->fd, USB_FS_INIT, &init) != 0) {
        if (errno != ENOTTY && errno != ENXIO && errno != EIO && errno != EBADF) {
            log_line("usb_hotplug: USB_FS_INIT failed for %s (%s)", sdev->dev_path, strerror(errno));
        }
        return 0;
    }

    sdev->in_index = 0;
    struct usb_fs_open open_in;
    int in_opened = 0;
    uint8_t try_ins[] = { in_addr, 0x81, 0x82, 0x83, 0x84 };
    for (size_t i = 0; i < sizeof(try_ins); i++) {
        if (try_ins[i] == 0) continue;
        memset(&open_in, 0, sizeof(open_in));
        open_in.max_bufsize = 64;
        open_in.max_frames = 1;
        open_in.ep_index = sdev->in_index;
        open_in.ep_no = try_ins[i];
        if (ioctl(sdev->fd, USB_FS_OPEN, &open_in) == 0) {
            in_addr = try_ins[i];
            in_opened = 1;
            break;
        }
    }
    if (!in_opened) {
        log_line("usb_hotplug: USB_FS_OPEN IN failed for %s (%s)", sdev->dev_path, strerror(errno));
        return 0;
    }

    sdev->has_out = 0;
    uint8_t try_outs[] = { out_addr, 0x02, 0x01, 0x03, 0x04 };
    for (size_t i = 0; i < sizeof(try_outs); i++) {
        if (try_outs[i] == 0) continue;
        sdev->out_index = 1;
        struct usb_fs_open open_out;
        memset(&open_out, 0, sizeof(open_out));
        open_out.max_bufsize = 64;
        open_out.max_frames = 1;
        open_out.ep_index = sdev->out_index;
        open_out.ep_no = try_outs[i];
        if (ioctl(sdev->fd, USB_FS_OPEN, &open_out) == 0) {
            out_addr = try_outs[i];
            sdev->has_out = 1;
            break;
        }
    }

    sdev->fs_frame[0] = sdev->rx_buf;
    sdev->fs_len[0] = sizeof(sdev->rx_buf);
    sdev->endpoints[0].ppBuffer = &sdev->fs_frame[0];
    sdev->endpoints[0].pLength = &sdev->fs_len[0];
    sdev->endpoints[0].nFrames = 1;
    sdev->endpoints[0].flags = USB_FS_FLAG_SINGLE_SHORT_OK;

    sdev->fs_frame[1] = sdev->tx_buf;
    sdev->fs_len[1] = sizeof(sdev->tx_buf);
    sdev->endpoints[1].ppBuffer = &sdev->fs_frame[1];
    sdev->endpoints[1].pLength = &sdev->fs_len[1];
    sdev->endpoints[1].nFrames = 1;
    sdev->endpoints[1].flags = USB_FS_FLAG_SINGLE_SHORT_OK;

    sdev->use_fs = 1;
    log_line("usb_hotplug: %s claimed via USB_FS (IN=0x%02x, OUT=0x%02x)",
             sdev->name, in_addr, out_addr);
    return 1;
}

static int usb_fs_recv_packet(usb_slot_device_t *dev, uint8_t *buffer, uint32_t length, int timeout_ms)
{
    if (!dev->use_fs) return -1;
    struct usb_fs_endpoint *ep = &dev->endpoints[dev->in_index];
    uint32_t ask_len = length > 64 ? 64 : length;
    dev->fs_len[dev->in_index] = ask_len;
    ep->timeout = (uint16_t)timeout_ms;

    struct usb_fs_start start;
    memset(&start, 0, sizeof(start));
    start.ep_index = dev->in_index;
    if (ioctl(dev->fd, USB_FS_START, &start) != 0) {
        if (errno != EBUSY) return -1;
    }

    int spins = timeout_ms / 4 + 1;
    while (spins-- > 0) {
        struct usb_fs_complete complete;
        memset(&complete, 0, sizeof(complete));
        complete.ep_index = dev->in_index;
        if (ioctl(dev->fd, USB_FS_COMPLETE, &complete) == 0) {
            if (ep->status == USB_ERR_NORMAL_COMPLETION || ep->status == USB_ERR_SHORT_XFER) {
                uint32_t n = dev->fs_len[dev->in_index];
                if (n > length) n = length;
                memcpy(buffer, dev->rx_buf, n);
                return (int)n;
            }
            return 0;
        }
        if (errno == EBUSY || errno == ETIMEDOUT || errno == EAGAIN || errno == EWOULDBLOCK) {
            /* Transfer still in progress or waiting for packet — continue select loop */
        } else {
            return -1;
        }

        struct timeval wait;
        fd_set rset, wset;
        FD_ZERO(&rset);
        FD_ZERO(&wset);
        FD_SET(dev->fd, &rset);
        FD_SET(dev->fd, &wset);
        wait.tv_sec = 0;
        wait.tv_usec = 4000;
        select(dev->fd + 1, &rset, &wset, NULL, &wait);
    }
    return 0;
}

static int usb_fs_send_packet(usb_slot_device_t *dev, const uint8_t *buffer, uint32_t length, int timeout_ms)
{
    if (!dev->use_fs || !dev->has_out) return -1;
    struct usb_fs_endpoint *ep = &dev->endpoints[dev->out_index];
    uint32_t send_len = length > 64 ? 64 : length;
    memcpy(dev->tx_buf, buffer, send_len);
    dev->fs_len[dev->out_index] = send_len;
    ep->timeout = (uint16_t)timeout_ms;

    struct usb_fs_start start;
    memset(&start, 0, sizeof(start));
    start.ep_index = dev->out_index;
    if (ioctl(dev->fd, USB_FS_START, &start) != 0) {
        if (errno != EBUSY) return -1;
    }

    int spins = timeout_ms / 5 + 1;
    while (spins-- > 0) {
        struct usb_fs_complete complete;
        memset(&complete, 0, sizeof(complete));
        complete.ep_index = dev->out_index;
        if (ioctl(dev->fd, USB_FS_COMPLETE, &complete) == 0) {
            return (ep->status == USB_ERR_NORMAL_COMPLETION || ep->status == USB_ERR_SHORT_XFER) ? (int)send_len : -1;
        }
        if (errno != EBUSY) return -1;
        usleep(4000);
    }
    return -1;
}

static void ack_gip_packet(usb_slot_device_t *dev, const uint8_t *report, int count)
{
    if (!dev->has_out || !report || count < 4) return;
    size_t offset = 0;
    while (offset + 4 <= (size_t)count) {
        const uint8_t *msg = report + offset;
        size_t payload = msg[3];
        if ((msg[3] & 0x80) || payload < 2 || payload > 60 || offset + 4 + payload > (size_t)count) break;
        offset += 4 + payload;
        if ((msg[1] & 0x10) == 0) continue;
        uint8_t client = (uint8_t)((msg[1] & 0x0f) | 0x20);
        uint8_t ack[13];
        memset(ack, 0, sizeof(ack));
        ack[0] = 0x01;
        ack[1] = client;
        ack[2] = msg[2];
        ack[3] = 0x09;
        ack[5] = msg[0];
        ack[6] = client;
        ack[7] = (uint8_t)payload;
        usb_fs_send_packet(dev, ack, sizeof(ack), 40);
    }
}

#if T598_FFB_ENABLE
/* Log the T598's interfaces/endpoints and return the interface that owns OUT 0x01 */
static int t598_log_usb_layout(usb_slot_device_t *dev)
{
    struct usb_gen_descriptor desc;
    uint8_t raw[512];
    int hid_iface = 0, cur_iface = 0;
    memset(&desc, 0, sizeof(desc));
    memset(raw, 0, sizeof(raw));
    desc.ugd_data = raw;
    desc.ugd_maxlen = sizeof(raw);
    if (ioctl(dev->fd, USB_GET_FULL_DESC, &desc) != 0) {
        log_line("usb_hotplug: T598 layout: USB_GET_FULL_DESC failed (%s)", strerror(errno));
        return 0;
    }
    int len = desc.ugd_actlen;
    if (len <= 0 || len > (int)sizeof(raw)) len = (int)sizeof(raw);
    log_line("usb_hotplug: T598 layout: %d descriptor bytes", len);
    for (int off = 0; off + 2 <= len; ) {
        int n = raw[off];
        if (n < 2 || off + n > len) break;
        uint8_t type = raw[off + 1];
        if (type == 0x04 && n >= 9) {
            cur_iface = raw[off + 2];
            log_line("usb_hotplug: T598 layout: interface %d alt %d class %02x/%02x/%02x, %d endpoints",
                     raw[off + 2], raw[off + 3], raw[off + 5], raw[off + 6], raw[off + 7], raw[off + 4]);
        } else if (type == 0x05 && n >= 7) {
            log_line("usb_hotplug: T598 layout:   endpoint 0x%02x attr %02x maxpacket %d interval %d",
                     raw[off + 2], raw[off + 3], raw[off + 4] | (raw[off + 5] << 8), raw[off + 6]);
            if (raw[off + 2] == 0x01) hid_iface = cur_iface;
        } else if (type == 0x21 && n >= 9) {
            log_line("usb_hotplug: T598 layout:   HID descriptor, report descriptor %d bytes",
                     raw[off + 7] | (raw[off + 8] << 8));
        }
        off += n;
    }
    return hid_iface;
}

/* Send one T598 command: interrupt OUT first; if the wheel doesn't take it,
 * switch to a HID SET_REPORT control request for this and later packets. */
static int t598_send(usb_slot_device_t *dev, const uint8_t *pkt, int len, int iface, int *use_ctrl, int step)
{
    if (!*use_ctrl && dev->use_fs && dev->has_out) {
        struct usb_fs_endpoint *ep = &dev->endpoints[dev->out_index];
        memcpy(dev->tx_buf, pkt, (size_t)len);
        dev->fs_len[dev->out_index] = (uint32_t)len;
        ep->timeout = 200;
        ep->status = 0xff;
        struct usb_fs_start start;
        memset(&start, 0, sizeof(start));
        start.ep_index = dev->out_index;
        int started = ioctl(dev->fd, USB_FS_START, &start) == 0;
        int done = 0, status = -1;
        long deadline = now_ms() + 400;
        while (started && now_ms() < deadline) {
            struct usb_fs_complete c;
            memset(&c, 0, sizeof(c));
            c.ep_index = dev->out_index;
            if (ioctl(dev->fd, USB_FS_COMPLETE, &c) == 0) {
                if (c.ep_index != dev->out_index) continue;
                done = 1;
                status = (int)ep->status;
                break;
            }
            if (errno != EBUSY) { status = -errno; break; }
            usleep(2000);
        }
        if (done && (status == USB_ERR_NORMAL_COMPLETION || status == USB_ERR_SHORT_XFER)) {
            log_line("usb_hotplug: T598 FFB pkt %d [%02x %02x %02x %02x] interrupt OK", step, pkt[0], pkt[1], pkt[2], pkt[3]);
            return 0;
        }
        if (!done && started) {
            struct usb_fs_stop stop;
            memset(&stop, 0, sizeof(stop));
            stop.ep_index = dev->out_index;
            ioctl(dev->fd, USB_FS_STOP, &stop);
            for (int i = 0; i < 20; i++) {
                struct usb_fs_complete c;
                memset(&c, 0, sizeof(c));
                if (ioctl(dev->fd, USB_FS_COMPLETE, &c) == 0) break;
                usleep(2000);
            }
        }
        log_line("usb_hotplug: T598 FFB pkt %d interrupt failed (started=%d done=%d status=%d errno=%d) - switching to control requests",
                 step, started, done, status, errno);
        *use_ctrl = 1;
    }

    /* HID SET_REPORT (output). Raw T248 setup packets have no report ID, so send them as report 0. */
    struct usb_ctl_request req;
    uint8_t buf[64];
    memcpy(buf, pkt, (size_t)len);
    memset(&req, 0, sizeof(req));
    req.ucr_request.bmRequestType = 0x21;
    req.ucr_request.bRequest = 0x09;
    USETW(req.ucr_request.wValue, 0x0200 | (pkt[0] == 0x60 ? 0x60 : 0x00));
    USETW(req.ucr_request.wIndex, iface);
    USETW(req.ucr_request.wLength, len);
    req.ucr_data = buf;
    if (ioctl(dev->fd, USB_DO_REQUEST, &req) == 0) {
        log_line("usb_hotplug: T598 FFB pkt %d [%02x %02x %02x %02x] control OK", step, pkt[0], pkt[1], pkt[2], pkt[3]);
        return 0;
    }
    log_line("usb_hotplug: T598 FFB pkt %d [%02x %02x %02x %02x] control failed (%s)",
             step, pkt[0], pkt[1], pkt[2], pkt[3], strerror(errno));
    return -1;
}
#endif

#if WHEELS_ENABLE
/* ---- Other racing wheels (wheels.h): inspector, layout and force feedback ---- */

/* Native-mode switches sent this session. Capped so a wheel that ignores the command
 * (and keeps coming back in compatibility mode) is not switched over and over. */
#define WHEEL_MAX_NATIVE_SWITCHES 3
static int s_wheel_native_switches = 0;

static uint16_t wheel_bcd(int fd)
{
#ifdef __PROSPERO__
    struct usb_device_descriptor dd;
    if (ioctl(fd, USB_GET_DEVICE_DESC, &dd) == 0) return UGETW(dd.bcdDevice);
#else
    (void)fd;
#endif
    return 0;
}

static void wheel_log_hex(const char *what, const uint8_t *p, int n)
{
    char line[32 * 3 + 1];
    for (int off = 0; off < n; off += 32) {
        int k = 0;
        line[0] = 0;
        for (int j = off; j < n && j < off + 32; j++)
            k += snprintf(line + k, sizeof(line) - (size_t)k, "%02x ", p[j]);
        log_line("usb_hotplug: wheel %s +%03d: %s", what, off, line);
    }
}

/* GET_DESCRIPTOR(HID report) for one interface. A read: the wheel is not changed. */
static int wheel_read_report_desc(int fd, int iface, int want, uint8_t *buf, int max)
{
    struct usb_ctl_request req;
    if (want <= 0 || want > max) want = max;
    memset(&req, 0, sizeof(req));
    req.ucr_request.bmRequestType = 0x81;
    req.ucr_request.bRequest = 0x06;
    USETW(req.ucr_request.wValue, 0x2200);
    USETW(req.ucr_request.wIndex, iface);
    USETW(req.ucr_request.wLength, want);
    req.ucr_data = buf;
    req.ucr_flags = USB_SHORT_XFER_OK;
    if (ioctl(fd, USB_DO_REQUEST, &req) != 0) return -1;
    return req.ucr_actlen > 0 ? (int)req.ucr_actlen : want;
}

static void wheel_log_layout(const wheel_layout_t *l)
{
    static const char *names[WHEEL_AXES] = { "X", "Y", "Z", "Rx", "Ry", "Rz", "Slider", "Dial" };
    log_line("usb_hotplug: wheel layout: report id %u, %u bits, %d buttons, hat %s",
             l->report_id, l->report_bits, l->button_count, l->hat.present ? "yes" : "no");
    for (int a = 0; a < WHEEL_AXES; a++) {
        const wheel_field_t *f = &l->axis[a];
        if (f->present)
            log_line("usb_hotplug: wheel layout:   %s at bit %u, %u bits, %ld..%ld",
                     names[a], f->bit, f->size, (long)f->lmin, (long)f->lmax);
    }
}

/* Log the wheel's descriptors (bcdDevice, configuration, HID report descriptors) and,
 * if `layout` is given, parse the first report descriptor that has a steering axis. */
static int wheel_inspect(int fd, uint16_t vid, uint16_t pid, wheel_layout_t *layout, int *hid_iface)
{
    struct usb_device_descriptor dd;
    if (ioctl(fd, USB_GET_DEVICE_DESC, &dd) == 0)
        log_line("usb_hotplug: wheel %04x:%04x bcdDevice %04x class %02x/%02x/%02x",
                 vid, pid, UGETW(dd.bcdDevice), dd.bDeviceClass, dd.bDeviceSubClass, dd.bDeviceProtocol);

    struct usb_gen_descriptor desc;
    uint8_t raw[512];
    memset(&desc, 0, sizeof(desc));
    memset(raw, 0, sizeof(raw));
    desc.ugd_data = raw;
    desc.ugd_maxlen = sizeof(raw);
    if (ioctl(fd, USB_GET_FULL_DESC, &desc) != 0) {
        log_line("usb_hotplug: wheel: USB_GET_FULL_DESC failed (%s)", strerror(errno));
        return 0;
    }
    int len = desc.ugd_actlen;
    if (len <= 0 || len > (int)sizeof(raw)) len = (int)sizeof(raw);
    wheel_log_hex("config", raw, len);

    int found = 0, cur_iface = 0, cur_class = 0;
    for (int off = 0; off + 2 <= len; ) {
        int n = raw[off];
        if (n < 2 || off + n > len) break;
        uint8_t type = raw[off + 1];
        if (type == 0x04 && n >= 9) {
            cur_iface = raw[off + 2];
            cur_class = raw[off + 5];
        } else if (type == 0x21 && n >= 9 && cur_class == 0x03) {
            uint8_t rd[1024];
            int want = raw[off + 7] | (raw[off + 8] << 8);
            int got = wheel_read_report_desc(fd, cur_iface, want, rd, (int)sizeof(rd));
            if (got <= 0) {
                log_line("usb_hotplug: wheel: interface %d report descriptor read failed (%s)", cur_iface, strerror(errno));
            } else {
                log_line("usb_hotplug: wheel: interface %d report descriptor, %d bytes", cur_iface, got);
                wheel_log_hex("report descriptor", rd, got);
                if (!found && layout && wheel_parse_report_desc(rd, (size_t)got, layout)) {
                    found = 1;
                    if (hid_iface) *hid_iface = cur_iface;
                    wheel_log_layout(layout);
                }
            }
        }
        off += n;
    }
    return found;
}

/* Send one force feedback command: interrupt OUT first, HID SET_REPORT if the wheel won't take it */
static int wheel_send(usb_slot_device_t *dev, const uint8_t *pkt, int len, int iface, int *use_ctrl, int step)
{
    if (!*use_ctrl && dev->use_fs && dev->has_out) {
        struct usb_fs_endpoint *ep = &dev->endpoints[dev->out_index];
        memcpy(dev->tx_buf, pkt, (size_t)len);
        dev->fs_len[dev->out_index] = (uint32_t)len;
        ep->timeout = 200;
        ep->status = 0xff;
        struct usb_fs_start start;
        memset(&start, 0, sizeof(start));
        start.ep_index = dev->out_index;
        int started = ioctl(dev->fd, USB_FS_START, &start) == 0;
        int done = 0, status = -1;
        long deadline = now_ms() + 400;
        while (started && now_ms() < deadline) {
            struct usb_fs_complete c;
            memset(&c, 0, sizeof(c));
            c.ep_index = dev->out_index;
            if (ioctl(dev->fd, USB_FS_COMPLETE, &c) == 0) {
                if (c.ep_index != dev->out_index) continue;
                done = 1;
                status = (int)ep->status;
                break;
            }
            if (errno != EBUSY) { status = -errno; break; }
            usleep(2000);
        }
        if (done && (status == USB_ERR_NORMAL_COMPLETION || status == USB_ERR_SHORT_XFER)) {
            log_line("usb_hotplug: wheel FFB pkt %d [%02x %02x %02x %02x] interrupt OK", step, pkt[0], pkt[1], pkt[2], pkt[3]);
            return 0;
        }
        if (!done && started) {
            struct usb_fs_stop stop;
            memset(&stop, 0, sizeof(stop));
            stop.ep_index = dev->out_index;
            ioctl(dev->fd, USB_FS_STOP, &stop);
            for (int i = 0; i < 20; i++) {
                struct usb_fs_complete c;
                memset(&c, 0, sizeof(c));
                if (ioctl(dev->fd, USB_FS_COMPLETE, &c) == 0) break;
                usleep(2000);
            }
        }
        log_line("usb_hotplug: wheel FFB pkt %d interrupt failed (started=%d done=%d status=%d) - switching to control requests",
                 step, started, done, status);
        *use_ctrl = 1;
    }

    struct usb_ctl_request req;
    uint8_t buf[64];
    memcpy(buf, pkt, (size_t)len);
    memset(&req, 0, sizeof(req));
    req.ucr_request.bmRequestType = 0x21;
    req.ucr_request.bRequest = 0x09;              /* SET_REPORT */
    USETW(req.ucr_request.wValue, 0x0200);        /* output report, no report ID */
    USETW(req.ucr_request.wIndex, iface);
    USETW(req.ucr_request.wLength, len);
    req.ucr_data = buf;
    if (ioctl(dev->fd, USB_DO_REQUEST, &req) == 0) {
        log_line("usb_hotplug: wheel FFB pkt %d [%02x %02x %02x %02x] control OK", step, pkt[0], pkt[1], pkt[2], pkt[3]);
        return 0;
    }
    log_line("usb_hotplug: wheel FFB pkt %d [%02x %02x %02x %02x] control failed (%s)",
             step, pkt[0], pkt[1], pkt[2], pkt[3], strerror(errno));
    return -1;
}
#endif /* WHEELS_ENABLE */

/* ---- Mayflash DolphinBar: interface 0 = keyboard, interface 1 = mouse + media keys ---- */

static void bar_find_in_endpoints(int fd, uint8_t ep_for_iface[2])
{
    struct usb_gen_descriptor desc;
    uint8_t raw[512];
    int cur_iface = -1;
    ep_for_iface[0] = ep_for_iface[1] = 0;
    memset(&desc, 0, sizeof(desc));
    memset(raw, 0, sizeof(raw));
    desc.ugd_data = raw;
    desc.ugd_maxlen = sizeof(raw);
    if (ioctl(fd, USB_GET_FULL_DESC, &desc) != 0) {
        log_line("usb_hotplug: light gun: USB_GET_FULL_DESC failed (%s)", strerror(errno));
        return;
    }
    int len = desc.ugd_actlen;
    if (len <= 0 || len > (int)sizeof(raw)) len = (int)sizeof(raw);
    for (int off = 0; off + 2 <= len; ) {
        int n = raw[off];
        if (n < 2 || off + n > len) break;
        uint8_t type = raw[off + 1];
        if (type == 0x04 && n >= 9) {
            cur_iface = raw[off + 2];
            log_line("usb_hotplug: light gun: interface %d class %02x/%02x/%02x, %d endpoints",
                     raw[off + 2], raw[off + 5], raw[off + 6], raw[off + 7], raw[off + 4]);
        } else if (type == 0x05 && n >= 7) {
            uint8_t addr = raw[off + 2], attr = raw[off + 3] & 0x03;
            log_line("usb_hotplug: light gun:   endpoint 0x%02x attr %02x maxpacket %d interval %d",
                     addr, raw[off + 3], raw[off + 4] | (raw[off + 5] << 8), raw[off + 6]);
            if ((addr & 0x80) && attr == 0x03 && cur_iface >= 0 && cur_iface < 2 && !ep_for_iface[cur_iface])
                ep_for_iface[cur_iface] = addr;
        }
        off += n;
    }
}

static int bar_setup(usb_slot_device_t *sdev)
{
    /* The PS5 uses the bar as its own mouse and keyboard: take both interfaces from it */
    for (int i = 0; i < 2; i++) {
        int iface = i;
        int active = ioctl(sdev->fd, USB_IFACE_DRIVER_ACTIVE, &iface) == 0;
        int detached = -1;
        if (active) {
            iface = i;
            detached = ioctl(sdev->fd, USB_IFACE_DRIVER_DETACH, &iface) == 0 ? 1 : 0;
        }
        log_line("usb_hotplug: light gun: interface %d system driver %s%s%s", i,
                 active ? "attached" : "not attached",
                 detached == 1 ? ", detached" : detached == 0 ? ", detach failed: " : "",
                 detached == 0 ? strerror(errno) : "");
        iface = i;
        ioctl(sdev->fd, USB_CLAIM_INTERFACE, &iface);
    }

    uint8_t eps[2];
    bar_find_in_endpoints(sdev->fd, eps);
    if (!eps[0]) eps[0] = 0x81;
    if (!eps[1]) eps[1] = 0x82;

    struct usb_fs_init init;
    memset(sdev->endpoints, 0, sizeof(sdev->endpoints));
    memset(&init, 0, sizeof(init));
    init.pEndpoints = sdev->endpoints;
    init.ep_index_max = 2;
    if (ioctl(sdev->fd, USB_FS_INIT, &init) != 0) {
        log_line("usb_hotplug: light gun: USB_FS_INIT failed (%s)", strerror(errno));
        return 0;
    }
    /* index 0: the mouse (interface 1), index 1: the keyboard (interface 0) */
    const uint8_t want[2] = { eps[1], eps[0] };
    int opened = 0;
    for (int idx = 0; idx < 2; idx++) {
        struct usb_fs_open o;
        memset(&o, 0, sizeof(o));
        o.max_bufsize = 64;
        o.max_frames = 1;
        o.ep_index = (uint8_t)idx;
        o.ep_no = want[idx];
        if (ioctl(sdev->fd, USB_FS_OPEN, &o) == 0) {
            opened |= 1 << idx;
        } else {
            log_line("usb_hotplug: light gun: USB_FS_OPEN 0x%02x failed (%s)", want[idx], strerror(errno));
        }
    }
    if (!(opened & 1)) {
        struct usb_fs_uninit u;
        memset(&u, 0, sizeof(u));
        ioctl(sdev->fd, USB_FS_UNINIT, &u);
        return 0;
    }
    sdev->fs_frame[0] = sdev->rx_buf;
    sdev->fs_len[0] = sizeof(sdev->rx_buf);
    sdev->endpoints[0].ppBuffer = &sdev->fs_frame[0];
    sdev->endpoints[0].pLength = &sdev->fs_len[0];
    sdev->endpoints[0].nFrames = 1;
    sdev->endpoints[0].flags = USB_FS_FLAG_SINGLE_SHORT_OK;
    sdev->fs_frame[1] = sdev->tx_buf;   /* the bar has no OUT endpoint: tx_buf holds keyboard reports */
    sdev->fs_len[1] = sizeof(sdev->tx_buf);
    sdev->endpoints[1].ppBuffer = &sdev->fs_frame[1];
    sdev->endpoints[1].pLength = &sdev->fs_len[1];
    sdev->endpoints[1].nFrames = 1;
    sdev->endpoints[1].flags = USB_FS_FLAG_SINGLE_SHORT_OK;
    sdev->in_index = 0;
    sdev->out_index = (opened & 2) ? 1 : 0xff;  /* reused: 1 = keyboard endpoint open */
    sdev->has_out = 0;
    sdev->use_fs = 1;
    log_line("usb_hotplug: light gun: reading mouse 0x%02x%s, keyboard 0x%02x%s",
             want[0], (opened & 1) ? "" : " (failed)", want[1], (opened & 2) ? "" : " (failed)");
    return 1;
}

static void bar_start(usb_slot_device_t *dev, int idx)
{
    dev->fs_len[idx] = 64;
    dev->endpoints[idx].timeout = 0; /* wait until the bar has something */
    struct usb_fs_start s;
    memset(&s, 0, sizeof(s));
    s.ep_index = (uint8_t)idx;
    ioctl(dev->fd, USB_FS_START, &s);
}

/* Ask the keyboard part for the keys held right now (HID GET_REPORT, input report).
 * Returns the report length, or -1. */
static int bar_get_keys(usb_slot_device_t *dev, uint8_t kb[8])
{
    struct usb_ctl_request req;
    memset(&req, 0, sizeof(req));
    memset(kb, 0, 8);
    req.ucr_request.bmRequestType = 0xa1;
    req.ucr_request.bRequest = 0x01;
    USETW(req.ucr_request.wValue, 0x0100);
    USETW(req.ucr_request.wIndex, 0);
    USETW(req.ucr_request.wLength, 8);
    req.ucr_data = kb;
    req.ucr_flags = USB_SHORT_XFER_OK;
    if (ioctl(dev->fd, USB_DO_REQUEST, &req) != 0) return -1;
    return req.ucr_actlen;
}

static void *bar_reader_worker(void *arg)
{
    usb_slot_device_t *dev = (usb_slot_device_t *)arg;
    lightgun_t g;
    pad_state_t st;
    lightgun_init(&g);
    int kbd_on = dev->out_index == 1;
    long last_push = 0, last_log = 0, last_poll = 0;
    int gone = 0, mouse_n = 0, kbd_n = 0, logged_first = 0;
    int bad[2] = {0, 0}, bad_logged = 0, last_status[2] = {0, 0};
    /* GET_REPORT polling: proves itself once it shows a held key; then it can release stuck keys */
    int poll_on = 1, poll_ok = 0, poll_fail = 0, poll_proven = 0, poll_logged = 0, poll_fixes = 0;

    log_line("usb_hotplug: light gun reader started on slot %d (%s)", dev->slot, dev->dev_path);
    bar_start(dev, 0);
    if (kbd_on) bar_start(dev, 1);

    while (!dev->stop_thread) {
        int got = 0;
        for (int guard = 0; guard < 16; guard++) {
            struct usb_fs_complete c;
            memset(&c, 0, sizeof(c));
            if (ioctl(dev->fd, USB_FS_COMPLETE, &c) != 0) {
                if (errno == EBUSY) gone = 0;
                else gone++;
                break;
            }
            gone = 0;
            int idx = c.ep_index;
            if (idx > 1) continue;
            int status = (int)dev->endpoints[idx].status;
            if (status == USB_ERR_NORMAL_COMPLETION || status == USB_ERR_SHORT_XFER) {
                uint32_t n = dev->fs_len[idx];
                const uint8_t *b = idx == 0 ? dev->rx_buf : dev->tx_buf;
                if (n > 64) n = 64;
                if (logged_first < 6 || (idx == 1 && logged_first < 30)) {
                    logged_first++;
                    log_line("usb_hotplug: light gun %s report %u bytes: %02x %02x %02x %02x %02x %02x %02x %02x",
                             idx == 0 ? "mouse" : "keyboard", n, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
                }
                if (idx == 0 && n >= 3 && b[0] == 0x02)
                    log_line("usb_hotplug: light gun +/- report: %02x %02x", b[1], b[2]);
                if (idx == 0) { if (lightgun_mouse_report(&g, b, n, now_ms())) mouse_n++; }
                else { if (lightgun_kbd_report(&g, b, n)) kbd_n++; }
                got = 1;
            } else {
                bad[idx]++;
                last_status[idx] = status;
                if (bad_logged < 20) {
                    bad_logged++;
                    log_line("usb_hotplug: light gun %s transfer status %d (len %u)",
                             idx == 0 ? "mouse" : "keyboard", status, dev->fs_len[idx]);
                }
                if (status == USB_ERR_STALLED) {
                    struct usb_fs_clear_stall_sync cs;
                    memset(&cs, 0, sizeof(cs));
                    cs.ep_index = (uint8_t)idx;
                    ioctl(dev->fd, USB_FS_CLEAR_STALL_SYNC, &cs);
                }
                if (status == USB_ERR_CANCELLED && dev->stop_thread) continue;
                usleep(2000);
            }
            if (!dev->stop_thread) bar_start(dev, idx);
        }

        long now = now_ms();
        /* the keys held right now, asked directly every 25 ms: a lost key-up report can't leave a key stuck */
        if (poll_on && now - last_poll >= 25) {
            last_poll = now;
            uint8_t kb[8];
            int n = bar_get_keys(dev, kb);
            if (n >= 3) {
                poll_ok++;
                int any = kb[2] != 0;
                if (poll_logged < 5 && (any || poll_ok == 1)) {
                    poll_logged++;
                    log_line("usb_hotplug: light gun key poll %d bytes: %02x %02x %02x %02x %02x %02x %02x %02x",
                             n, kb[0], kb[1], kb[2], kb[3], kb[4], kb[5], kb[6], kb[7]);
                }
                if (any && !poll_proven) {
                    poll_proven = 1;
                    log_line("usb_hotplug: light gun key poll works - it now decides when keys are released");
                }
                if (poll_proven) {
                    if (g.mods != kb[0])
                        log_line("usb_hotplug: light gun modifier keys 0x%02x (Home = PS if 0x08/0x80)", kb[0]);
                    if (memcmp(g.keys, kb + 2, 6) != 0 || g.mods != kb[0]) {
                        if (!any) poll_fixes++;
                        lightgun_kbd_report(&g, kb, 8);
                        got = 1;
                    }
                }
            } else if (++poll_fail >= 20 && !poll_ok) {
                poll_on = 0;
                log_line("usb_hotplug: light gun key poll not supported by the bar (%s) - using its reports only",
                         strerror(errno));
            }
        }

        /* refresh at least every 20 ms: the bar only reports changes, and the
         * virtual pad goes neutral without updates */
        if (got || now - last_push >= 20) {
            lightgun_state(&g, &st, now);
            if (g.mode_changed) {
                g.mode_changed = 0;
                log_line("usb_hotplug: light gun aiming switched to %s",
                         g.stick_mode == 2 ? "follow: the left stick moves the cursor (PS2 / Dreamcast)" :
                         g.stick_mode ? "the left stick (MAME / RetroArch)" : "tilt (PSXS5)");
                notify_ps5("Light gun: %s", g.stick_mode == 2 ? "FOLLOW mode (PS2 / Dreamcast)" :
                           g.stick_mode ? "STICK mode (MAME)" : "TILT mode (PSXS5)");
            }
            if (g.keys_changed) {
                g.keys_changed = 0;
                log_line("usb_hotplug: light gun keys held: %02x %02x %02x %02x (mods %02x; 29 = 1, 28 = 2, 52/51/50/4f = up/down/left/right)",
                         g.keys[0], g.keys[1], g.keys[2], g.keys[3], g.mods);
            }
            if (g.speed_changed) {
                g.speed_changed = 0;
                log_line("usb_hotplug: light gun follow speed %.2f screens/s", (double)g.follow_speed);
                notify_ps5("Light gun follow speed: %.2f", (double)g.follow_speed);
            }
            st.conn_type = dev->conn_type;
            st.vid = dev->vid;
            st.pid = dev->pid;
            snprintf(st.controller_name, sizeof(st.controller_name), "%s", dev->name);
            vpad_update(dev->slot, &st);
            last_push = now;
        }
        if (now - last_log >= 1000 && (mouse_n || kbd_n || bad[0] || bad[1] || poll_fixes)) {
            last_log = now;
            log_line("usb_hotplug: light gun aim %d,%d%s buttons 0x%08x (mouse %d, keyboard %d reports; errors %d/%d, last %d/%d; releases fixed %d)",
                     (int)g.fx, (int)g.fy, g.offscreen ? " off screen" : "", (unsigned)st.buttons, mouse_n, kbd_n,
                     bad[0], bad[1], last_status[0], last_status[1], poll_fixes);
            mouse_n = kbd_n = bad[0] = bad[1] = poll_fixes = 0;
        }
        if (gone >= 200) {
            log_line("usb_hotplug: light gun on slot %d is gone (%s) - letting go", dev->slot, strerror(errno));
            dev->stop_thread = 1;
            break;
        }

        usleep(2000);
    }

    for (int idx = 0; idx < 2; idx++) {
        struct usb_fs_stop s;
        memset(&s, 0, sizeof(s));
        s.ep_index = (uint8_t)idx;
        ioctl(dev->fd, USB_FS_STOP, &s);
    }
    struct usb_fs_uninit u;
    memset(&u, 0, sizeof(u));
    ioctl(dev->fd, USB_FS_UNINIT, &u);
    dev->use_fs = 0;
    log_line("usb_hotplug: light gun reader stopped for slot %d", dev->slot);
    return NULL;
}

#endif /* __PROSPERO__ */

static void *usb_reader_worker(void *arg)
{
    usb_slot_device_t *dev = (usb_slot_device_t *)arg;
    uint8_t report[256];
    pad_state_t st;
    
    long last_data_time = now_ms();
    long last_led_time = 0;
    long last_log_t = 0;
    int consecutive_errors = 0;

    log_line("usb_hotplug: Reader thread started for slot %d (%s on %s)",
             dev->slot, dev->name, dev->dev_path);

#if WHEELS_ENABLE
    wheel_layout_t wl;
    wheel_state_t ws;
    const wheel_profile_t *wp = NULL;
    int wheel_ffb_on = 0, wheel_iface = 0, wheel_use_ctrl = 0;
    long wheel_raw_until = 0, wheel_raw_t = 0;
    uint8_t wheel_last[64];
    int wheel_last_n = 0;
    memset(&wl, 0, sizeof(wl));
    memset(&ws, 0, sizeof(ws));
    if (dev->type == CTRL_WHEEL) {
        wp = wheel_find_dev(dev->vid, dev->pid, wheel_bcd(dev->fd));
#ifdef __PROSPERO__
        if (!wheel_inspect(dev->fd, dev->vid, dev->pid, &wl, &wheel_iface))
            log_line("usb_hotplug: wheel: no steering axis found in the descriptors; logging raw reports only");
#endif
        wheel_raw_until = now_ms() + WHEEL_RAW_LOG_SEC * 1000L;
        if (wp && wp->lg_native_switch) {
            /* Compatibility mode: ask for native mode; the wheel then disconnects and
             * comes back under its own product ID, where it is set up for real. */
            uint8_t pkt[7];
            int len = wheel_lg_native_packet(wp, pkt);
            s_wheel_native_switches++;
            int ok = len > 0 && dev->fd >= 0 &&
                     wheel_send(dev, pkt, len, wheel_iface, &wheel_use_ctrl, 50) == 0;
            log_line("usb_hotplug: %s: native mode switch %s (attempt %d)",
                     dev->name, ok ? "sent" : "FAILED", s_wheel_native_switches);
            notify_ps5(ok ? "%s: switching to full mode (900 degrees)..."
                          : "%s: could not switch to full mode. Please share your OmniPad log", dev->name);
        } else {
            notify_ps5("%s: experimental support. Please share your OmniPad log", dev->name);
        }
#ifdef __PROSPERO__
        if (wp && wp->ffb == WHEEL_FFB_LOGITECH && wl.ok && dev->fd >= 0) {
            uint8_t pkt[7];
            int sent = 0, failed = 0;
            for (int step = 0; ; step++) {
                int len = wheel_lg_start_packet(step, pkt);
                if (len == 0) break;
                if (len < 0) continue;
                if (wheel_send(dev, pkt, len, wheel_iface, &wheel_use_ctrl, step) == 0) sent++;
                else failed++;
                usleep(10000);
            }
            wheel_ffb_on = sent > 0;
            log_line("usb_hotplug: wheel centering spring: %d sent, %d failed (spring %d%%, range %d)",
                     sent, failed, WHEEL_LG_SPRING_PCT, WHEEL_LG_RANGE_DEG);
        }
#endif
    }
#endif

#ifdef __PROSPERO__
    int is_xbox_one = (dev->type == CTRL_XBOX_XINPUT && dev->vid == 0x045e && dev->pid != 0x028e);
    int is_genuine_x360 = (dev->type == CTRL_XBOX_XINPUT && dev->vid == 0x045e && dev->pid == 0x028e);
    if (dev->use_fs && dev->has_out && is_xbox_one) {
        static const uint8_t power_on[] = {0x05, 0x20, 0x00, 0x01, 0x00};
        static const uint8_t s_init[] = {
            0x05, 0x20, 0x00, 0x0f, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x55, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
        };
        static const uint8_t led_on[] = {0x0a, 0x20, 0x00, 0x03, 0x00, 0x01, 0x14};
        usb_fs_send_packet(dev, power_on, sizeof(power_on), 80);
        usleep(10000);
        usb_fs_send_packet(dev, s_init, sizeof(s_init), 80);
        usleep(10000);
        usb_fs_send_packet(dev, led_on, sizeof(led_on), 80);
        log_line("usb_hotplug: GIP power/s_init/led sent on slot %d", dev->slot);
    }
#if T598_FFB_ENABLE
    int t598_ffb_on = 0, t598_iface = 0, t598_use_ctrl = 0;
    int t598_rumble_on = 0;
    long t598_rumble_t = 0, t598_rumble_log_t = 0;
    uint16_t t598_rumble_mag = 0, t598_rumble_period = 50;
    if (dev->type == CTRL_THRUSTMASTER_T598 && dev->fd >= 0) {
        uint8_t pkt[64];
        int sent = 0, failed = 0;
        t598_iface = t598_log_usb_layout(dev);
        log_line("usb_hotplug: T598 FFB start (use_fs=%d has_out=%d iface=%d skip_setup=%d autocenter=%d%%)",
                 dev->use_fs, dev->has_out, t598_iface, T598_FFB_SKIP_SETUP, T598_FFB_AUTOCENTER_PCT);
        for (int step = 0; ; step++) {
            int len = t598_ffb_start_packet(step, pkt);
            if (len == 0) break;
            if (len < 0) continue; /* step turned off in this build */
            if (t598_send(dev, pkt, len, t598_iface, &t598_use_ctrl, step) == 0) sent++;
            else failed++;
            usleep(10000);
        }
        t598_ffb_on = sent > 0;
        if (t598_ffb_on && T598_FFB_RUMBLE_PCT > 0) {
            t598_rumble_on = 1;
            vib_bridge_start();
        }
        log_line("usb_hotplug: T598 centering spring: %d sent, %d failed, via %s (spring %d%%, max %d%%, gain %d%%)",
                 sent, failed, t598_use_ctrl ? "control" : "interrupt",
                 T598_FFB_SPRING_PCT, T598_FFB_MAX_PCT, T598_FFB_GAIN_PCT);
    }
#endif
#endif

    while (!dev->stop_thread) {
        long cur_time = now_ms();

#ifdef __PROSPERO__
        /* Send periodic Player 1 LED / keepalive ONLY for genuine Microsoft Xbox 360 controller */
        if (dev->use_fs && dev->has_out && is_genuine_x360 && (cur_time - last_led_time > 1500)) {
            last_led_time = cur_time;
            uint8_t x360_led[] = { 0x01, 0x03, 0x06 };
            usb_fs_send_packet(dev, x360_led, sizeof(x360_led), 40);
        }
#if T598_FFB_ENABLE
        /* Game rumble -> wheel vibration, at most every 20 ms and only on change */
        if (t598_rumble_on && cur_time - t598_rumble_t >= 20) {
            t598_rumble_t = cur_time;
            uint8_t large = 0, small = 0;
            int hooked = vib_bridge_get(&large, &small);
            uint16_t mag = 0, period = 60;
            if (hooked) t598_rumble_map(large, small, &mag, &period);
            int diff = (int)mag - (int)t598_rumble_mag;
            if (diff < 0) diff = -diff;
            if (period != t598_rumble_period || diff > 0x180 || (mag == 0 && t598_rumble_mag != 0)) {
                uint8_t pkt[64];
                int len = t598_ffb_rumble_update(pkt, mag, period);
                if (t598_send(dev, pkt, len, t598_iface, &t598_use_ctrl, 200) == 0) {
                    t598_rumble_mag = mag;
                    t598_rumble_period = period;
                }
                if (cur_time - t598_rumble_log_t > 1000) {
                    t598_rumble_log_t = cur_time;
                    log_line("usb_hotplug: T598 rumble large=%u small=%u -> magnitude %u period %u ms",
                             large, small, mag, period);
                }
            }
        }
#endif
#endif

        int n = 0;
#ifdef __PROSPERO__
        if (dev->use_fs) {
            n = usb_fs_recv_packet(dev, report, sizeof(report), 15);
            if (n > 0 && is_xbox_one) {
                ack_gip_packet(dev, report, n);
            }
        }
#else
        for (int i = 0; i < 6; i++) {
            if (dev->ep_fd[i] >= 0) {
                ssize_t rb = read(dev->ep_fd[i], report, sizeof(report));
                if (rb > 0) { n = (int)rb; break; }
            }
        }
        if (n <= 0 && dev->fd >= 0) {
            ssize_t rb = read(dev->fd, report, sizeof(report));
            if (rb > 0) n = (int)rb;
        }
#endif

        if (n > 0) {
            consecutive_errors = 0;
            int parsed;
#if WHEELS_ENABLE
            if (dev->type == CTRL_WHEEL) {
                /* Layout from the wheel's own descriptor; never the generic gamepad guess */
                parsed = wheel_parse_input(wp, &wl, &ws, report, (size_t)n, &st);
                int keep = n > (int)sizeof(wheel_last) ? (int)sizeof(wheel_last) : n;
                if (cur_time < wheel_raw_until && cur_time - wheel_raw_t >= 100 &&
                    (keep != wheel_last_n || memcmp(report, wheel_last, (size_t)keep) != 0)) {
                    wheel_raw_t = cur_time;
                    memcpy(wheel_last, report, (size_t)keep);
                    wheel_last_n = keep;
                    wheel_log_hex("input", report, n);
                }
            } else
#endif
            {
            parsed = usb_parse_input_report(dev->type, report, (size_t)n, &st);
            /* The T598 also sends vendor/force-feedback reports; don't misread them as a gamepad */
            if (!parsed && dev->type != CTRL_THRUSTMASTER_T598) {
                parsed = usb_parse_input_report(CTRL_GENERIC_HID, report, (size_t)n, &st);
            }
            }
            if (parsed) {
                st.conn_type = dev->conn_type;
                st.vid = dev->vid;
                st.pid = dev->pid;
                snprintf(st.controller_name, sizeof(st.controller_name), "%s", dev->name);
                /* If 2.4G dongle was in standby / slot freed, re-arm the virtual pad */
                if (dev->conn_type == CONN_USB_DONGLE_24G && vpad_slot_is_free(dev->slot)) {
                    log_line("usb_hotplug: slot %d 2.4G controller active — re-arming virtual pad", dev->slot);
                    vpad_add(dev->slot, dev->conn_type, dev->name);
                }
                vpad_update(dev->slot, &st);
                last_data_time = cur_time;

                if (st.buttons != 0 && (cur_time - last_log_t > 300)) {
                    last_log_t = cur_time;
                    log_line("usb_hotplug: slot %d button press 0x%08x (LX=%d LY=%d)",
                             dev->slot, (unsigned)st.buttons, st.lx, st.ly);
                }
            } else if (cur_time - last_log_t > 2000) {
                last_log_t = cur_time;
                log_line("usb_hotplug: slot %d unparsed %d bytes: %02x %02x %02x %02x %02x %02x",
                         dev->slot, n, report[0], report[1], report[2], report[3], report[4], report[5]);
            }
        } else if (n < 0) {
            consecutive_errors++;
            if (consecutive_errors >= 50) {
                log_line("usb_hotplug: slot %d disconnected (read error n=%d, errs=%d) — terminating reader",
                         dev->slot, n, consecutive_errors);
                dev->stop_thread = 1;
                break;
            }
        } else if (cur_time - last_data_time > 3000 && cur_time - last_log_t > 3000) {
            last_log_t = cur_time;
            log_line("usb_hotplug: slot %d idle/standby (n=%d, use_fs=%d)",
                     dev->slot, n, dev->use_fs);
            /* If 2.4G dongle receives no packets for > 60 seconds (1 minute), release vpad to free user profile */
            if (dev->conn_type == CONN_USB_DONGLE_24G && (cur_time - last_data_time > 60000)) {
                if (!vpad_slot_is_free(dev->slot)) {
                    log_line("usb_hotplug: slot %d 2.4G dongle idle for 60s — releasing virtual pad to standby", dev->slot);
                    vpad_remove(dev->slot);
                }
            }
        }

        usleep(4000); /* ~250 Hz polling tick */
    }


#ifdef __PROSPERO__
#if WHEELS_ENABLE
    if (wheel_ffb_on && dev->fd >= 0) {
        uint8_t pkt[7];
        for (int step = 0; ; step++) {
            int len = wheel_lg_stop_packet(step, pkt);
            if (len <= 0) break;
            if (wheel_send(dev, pkt, len, wheel_iface, &wheel_use_ctrl, 100 + step) < 0) break;
            usleep(10000);
        }
        log_line("usb_hotplug: wheel force feedback released on slot %d", dev->slot);
    }
#endif
#if T598_FFB_ENABLE
    /* Release the motor before letting go of the wheel */
    if (t598_rumble_on) {
        vib_bridge_stop();
        t598_rumble_on = 0;
    }
    if (t598_ffb_on && dev->fd >= 0) {
        uint8_t pkt[64];
        for (int step = 0; ; step++) {
            int len = t598_ffb_stop_packet(step, pkt);
            if (len <= 0) break;
            if (t598_send(dev, pkt, len, t598_iface, &t598_use_ctrl, 100 + step) < 0) break;
            usleep(10000);
        }
        log_line("usb_hotplug: T598 force feedback released on slot %d", dev->slot);
    }
#endif
    if (dev->use_fs && dev->fd >= 0) {
        struct usb_fs_uninit uninit;
        memset(&uninit, 0, sizeof(uninit));
        ioctl(dev->fd, USB_FS_UNINIT, &uninit);
        dev->use_fs = 0;
    }
#endif

    log_line("usb_hotplug: Reader thread stopped for slot %d", dev->slot);
    return NULL;
}

static int is_device_claimed(const char *path)
{
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (g_usb_hotplug.devices[i].active &&
            strcmp(g_usb_hotplug.devices[i].dev_path, path) == 0) {
            return 1;
        }
    }
    return 0;
}

static int find_free_slot(void)
{
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (!g_usb_hotplug.devices[i].active && vpad_slot_is_free(i)) {
            return i;
        }
    }
    return -1;
}

static usb_controller_type_t usb_inspect_descriptors(int fd, const char **name_out)
{
#ifdef __PROSPERO__
    struct usb_gen_descriptor desc;
    uint8_t raw[512];
    memset(&desc, 0, sizeof(desc));
    memset(raw, 0, sizeof(raw));
    desc.ugd_data = raw;
    desc.ugd_maxlen = sizeof(raw);
    if (ioctl(fd, USB_GET_FULL_DESC, &desc) != 0) return CTRL_UNKNOWN;
    int len = desc.ugd_actlen;
    if (len <= 0 || len > (int)sizeof(raw)) len = (int)sizeof(raw);

    int offset = 0;
    while (offset + 2 <= len) {
        int entry = raw[offset];
        if (entry < 2 || offset + entry > len) break;
        uint8_t bDescriptorType = raw[offset + 1];
        if (bDescriptorType == 0x04 && entry >= 9) { /* Interface descriptor */
            uint8_t if_class = raw[offset + 5];
            uint8_t if_subclass = raw[offset + 6];

            /* Xbox 360 / XInput interface (Class 0xFF, SubClass 0x5D) */
            if (if_class == 0xFF && if_subclass == 0x5D) {
                if (name_out) *name_out = "XInput Compatible Controller";
                return CTRL_XBOX_XINPUT;
            }
        }
        offset += entry;
    }
#else
    (void)fd; (void)name_out;
#endif
    return CTRL_UNKNOWN;
}

static void probe_usb_devices(void)
{
    char path[32];

    for (int bus = 0; bus <= 5; bus++) {
        for (int dev = 1; dev <= 20; dev++) {
            snprintf(path, sizeof(path), "/dev/ugen%d.%d", bus, dev);

            if (is_device_claimed(path)) continue;

            int fd = open(path, O_RDWR | O_NONBLOCK);
            if (fd < 0) continue;

            uint16_t vid = 0, pid = 0;
#ifdef __PROSPERO__
            struct usb_device_descriptor dd;
            if (ioctl(fd, USB_GET_DEVICE_DESC, &dd) == 0) {
                vid = UGETW(dd.idVendor);
                pid = UGETW(dd.idProduct);

                /* Explicitly ignore non-gamepad classes:
                 * 0x08 = Mass Storage, 0x09 = Hub, 0x02 = CDC, 0x01 = Audio, 0x0e = Video, 0xE0 = Bluetooth */
                if (dd.bDeviceClass == 0x08 || dd.bDeviceClass == 0x09 ||
                    dd.bDeviceClass == 0x02 || dd.bDeviceClass == 0x01 ||
                    dd.bDeviceClass == 0x0e || dd.bDeviceClass == 0xE0) {
                    close(fd);
                    continue;
                }
            }
#endif
            if (vid == 0 && pid == 0) {
                close(fd);
                continue;
            }

            const char *ctrl_name = NULL;
            usb_controller_type_t ctype = usb_identify_controller(vid, pid, &ctrl_name);

            /* If not found by VID/PID, inspect raw USB descriptors for XInput or HID classes */
            if (ctype == CTRL_UNKNOWN) {
                ctype = usb_inspect_descriptors(fd, &ctrl_name);
            }
#if WHEELS_ENABLE
            /* Other racing wheels: only devices nothing above recognized */
            if (ctype == CTRL_UNKNOWN) {
                const wheel_profile_t *w = wheel_find_dev(vid, pid, wheel_bcd(fd));
                if (w && w->lg_native_switch && s_wheel_native_switches >= WHEEL_MAX_NATIVE_SWITCHES)
                    w = NULL; /* it keeps coming back in compatibility mode: leave it alone */
                if (w && w->supported) {
                    ctype = CTRL_WHEEL;
                    ctrl_name = w->name;
                }
            }
#endif

            if (vid != 0 || pid != 0) {
                uint32_t packed = ((uint32_t)vid << 16) | pid;
                if (s_last_seen[bus][dev] != packed) {
                    s_last_seen[bus][dev] = packed;
                    log_line("usb_hotplug: Device discovered on %s (VID 0x%04x, PID 0x%04x, type %d: %s)",
                             path, vid, pid, (int)ctype, ctrl_name ? ctrl_name : "unrecognized");
#if WHEELS_ENABLE && defined(__PROSPERO__)
                    /* Wheel inspector: log a wheel we can't drive yet, but leave it alone */
                    if (ctype == CTRL_UNKNOWN && wheel_is_candidate(vid, pid)) {
                        const wheel_profile_t *w = wheel_find(vid, pid);
                        const char *wname = w ? w->name : "Racing wheel";
                        wheel_layout_t lay;
                        wheel_inspect(fd, vid, pid, &lay, NULL);
                        log_line("usb_hotplug: %s (%04x:%04x) is not supported yet; descriptors logged above",
                                 wname, vid, pid);
                        if (w && w->hint)
                            notify_ps5("%s: %s", wname, w->hint);
                        else
                            notify_ps5("%s (%04x:%04x) found, not supported yet. Share your OmniPad log to help add it",
                                       wname, vid, pid);
                    }
#endif
                }
            }

            /* Skip non-gamepad / unrecognized devices (flash drives, keyboards, SSDs) */
            if (ctype == CTRL_UNKNOWN) {
                close(fd);
                continue;
            }

            int slot = find_free_slot();
            if (slot < 0) {
                log_line("usb_hotplug: No free vpad slot for %s (%04x:%04x)", ctrl_name, vid, pid);
                close(fd);
                return;
            }

            log_line("usb_hotplug: Claiming %s on %s (slot %d)", ctrl_name, path, slot);

            /* Perform controller-specific wake-up / LED handshake */
            usb_init_controller_handshake(fd, ctype);

            usb_slot_device_t *sdev = &g_usb_hotplug.devices[slot];
            memset(sdev, 0, sizeof(usb_slot_device_t));
            sdev->active = 1;
            sdev->slot = slot;
            sdev->fd = fd;
            snprintf(sdev->dev_path, sizeof(sdev->dev_path), "%s", path);
            sdev->vid = vid;
            sdev->pid = pid;
            sdev->type = ctype;
            sdev->name = ctrl_name;
            sdev->stop_thread = 0;

#ifdef __PROSPERO__
            if (ctype == CTRL_MAYFLASH_BAR) {
                if (!bar_setup(sdev)) {
                    log_line("usb_hotplug: could not take over the light gun on %s, closing", path);
                    close(fd);
                    memset(sdev, 0, sizeof(usb_slot_device_t));
                    continue;
                }
            } else
            if (!usb_fs_setup_device(sdev)) {
                log_line("usb_hotplug: Failed to setup usb_fs for %s, closing", path);
                close(fd);
                memset(sdev, 0, sizeof(usb_slot_device_t));
                continue;
            }
#else
            for (int ep = 1; ep <= 6; ep++) {
                char ep_path[40];
                snprintf(ep_path, sizeof(ep_path), "%s.%d", path, ep);
                sdev->ep_fd[ep - 1] = open(ep_path, O_RDONLY | O_NONBLOCK);
            }
#endif
            int is_dongle = (vid == 0x045e && pid == 0x0719) ||
                            (vid == 0x045e && (pid == 0x02e6 || pid == 0x02fe)) ||
                            (vid == 0x1a34) ||
                            (vid == 0x2345 && pid == 0xe02f) ||
                            (vid == 0x2dc8) ||
                            (ctrl_name && (strstr(ctrl_name, "Dongle") != NULL ||
                                           strstr(ctrl_name, "Adapter") != NULL ||
                                           strstr(ctrl_name, "Receiver") != NULL));
            sdev->conn_type = is_dongle ? CONN_USB_DONGLE_24G : CONN_USB_WIRED;

            vpad_add(slot, sdev->conn_type, ctrl_name);
#ifdef __PROSPERO__
            if (ctype == CTRL_MAYFLASH_BAR)
                pthread_create(&sdev->thread, NULL, bar_reader_worker, sdev);
            else
#endif
            pthread_create(&sdev->thread, NULL, usb_reader_worker, sdev);
        }
    }
}

int usb_hotplug_init(void)
{
    memset(&g_usb_hotplug, 0, sizeof(g_usb_hotplug));
    pthread_mutex_init(&g_usb_hotplug.lock, NULL);
    log_line("usb_hotplug: Initialized USB hotplug manager");
    return 1;
}

void usb_hotplug_poll(long now)
{
    /* Scan every 1500 ms */
    if (now - g_usb_hotplug.last_scan_time < 1500) return;
    g_usb_hotplug.last_scan_time = now;

    int dead[MAX_SLOTS];
    int n_dead = 0;

    pthread_mutex_lock(&g_usb_hotplug.lock);
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (g_usb_hotplug.devices[i].active) {
            if (access(g_usb_hotplug.devices[i].dev_path, F_OK) != 0 ||
                g_usb_hotplug.devices[i].stop_thread) {
                log_line("usb_hotplug: Controller disconnected from %s (slot %d)",
                         g_usb_hotplug.devices[i].dev_path, i);
                g_usb_hotplug.devices[i].stop_thread = 1;
                dead[n_dead++] = i;
            }
        }
    }
    pthread_mutex_unlock(&g_usb_hotplug.lock);

    /* Join and release resources WITHOUT holding the hotplug lock */
    for (int d = 0; d < n_dead; d++) {
        int i = dead[d];
        pthread_join(g_usb_hotplug.devices[i].thread, NULL);

        pthread_mutex_lock(&g_usb_hotplug.lock);
        int bus = 0, dev_idx = 0;
        if (sscanf(g_usb_hotplug.devices[i].dev_path, "/dev/ugen%d.%d", &bus, &dev_idx) == 2) {
            if (bus >= 0 && bus < 6 && dev_idx >= 0 && dev_idx < 21) {
                s_last_seen[bus][dev_idx] = 0;
            }
        }
#ifndef __PROSPERO__
        for (int e = 0; e < 6; e++) {
            if (g_usb_hotplug.devices[i].ep_fd[e] >= 0) {
                close(g_usb_hotplug.devices[i].ep_fd[e]);
                g_usb_hotplug.devices[i].ep_fd[e] = -1;
            }
        }
#endif
        if (g_usb_hotplug.devices[i].fd >= 0) {
            close(g_usb_hotplug.devices[i].fd);
            g_usb_hotplug.devices[i].fd = -1;
        }
        vpad_remove(i);
        memset(&g_usb_hotplug.devices[i], 0, sizeof(usb_slot_device_t));
        pthread_mutex_unlock(&g_usb_hotplug.lock);
    }

    pthread_mutex_lock(&g_usb_hotplug.lock);
    probe_usb_devices();
    pthread_mutex_unlock(&g_usb_hotplug.lock);
}

void usb_hotplug_cleanup(void)
{
    pthread_mutex_lock(&g_usb_hotplug.lock);
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (g_usb_hotplug.devices[i].active) {
            g_usb_hotplug.devices[i].stop_thread = 1;
        }
    }
    pthread_mutex_unlock(&g_usb_hotplug.lock);

    for (int i = 0; i < MAX_SLOTS; i++) {
        if (g_usb_hotplug.devices[i].active) {
            pthread_join(g_usb_hotplug.devices[i].thread, NULL);
#ifndef __PROSPERO__
            for (int e = 0; e < 6; e++) {
                if (g_usb_hotplug.devices[i].ep_fd[e] >= 0) {
                    close(g_usb_hotplug.devices[i].ep_fd[e]);
                    g_usb_hotplug.devices[i].ep_fd[e] = -1;
                }
            }
#endif
            if (g_usb_hotplug.devices[i].fd >= 0) {
                close(g_usb_hotplug.devices[i].fd);
                g_usb_hotplug.devices[i].fd = -1;
            }
            vpad_remove(i);
            memset(&g_usb_hotplug.devices[i], 0, sizeof(usb_slot_device_t));
        }
    }
}
