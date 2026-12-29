/*
 * DolphinBar over FreeBSD ugen (/dev/ugenB.D) with USB_FS transfers.
 * The ioctl sequence follows PS5 Control Hub (GPL-3.0-or-later, coru182),
 * which documents that one fd has a single completion queue for all endpoints.
 */
#include "usb.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>

#define REPORT_MAX 64

struct usb_bar {
    int fd;
    int iface[GM_SLOTS];
    uint8_t ep[GM_SLOTS];
    int n;
    int inited;
    int in_flight[GM_SLOTS];
    struct usb_fs_endpoint fs[GM_SLOTS];
    uint8_t buf[GM_SLOTS][REPORT_MAX];
    void *bufs[GM_SLOTS][1];
    uint32_t lens[GM_SLOTS][1];
    uint32_t req_len[GM_SLOTS];
};

static int control(int fd, uint8_t type, uint8_t request, uint16_t value, uint16_t index,
                   void *data, uint16_t len)
{
    struct usb_ctl_request req;
    memset(&req, 0, sizeof(req));
    req.ucr_data = data;
    req.ucr_request.bmRequestType = type;
    req.ucr_request.bRequest = request;
    USETW(req.ucr_request.wValue, value);
    USETW(req.ucr_request.wIndex, index);
    USETW(req.ucr_request.wLength, len);
    return ioctl(fd, USB_DO_REQUEST, &req);
}

/* Lists the HID interfaces that have an interrupt IN endpoint. */
static void find_endpoints(usb_bar_t *bar, int verbose)
{
    uint8_t d[512];
    memset(d, 0, sizeof(d));
    if (control(bar->fd, UT_READ_DEVICE, UR_GET_DESCRIPTOR, UDESC_CONFIG << 8, 0, d, 9) != 0) {
        printf("usb: config descriptor header failed, errno=%d\n", errno);
        return;
    }
    int total = d[2] | (d[3] << 8);
    if (total > (int)sizeof(d)) total = sizeof(d);
    if (control(bar->fd, UT_READ_DEVICE, UR_GET_DESCRIPTOR, UDESC_CONFIG << 8, 0, d,
                (uint16_t)total) != 0) {
        printf("usb: config descriptor failed, errno=%d\n", errno);
        return;
    }

    int iface = -1, is_hid = 0;
    for (int i = 0; i + 2 <= total && d[i] >= 2 && i + d[i] <= total; i += d[i]) {
        if (d[i + 1] == UDESC_INTERFACE && d[i] >= 9) {
            iface = d[i + 2];
            is_hid = d[i + 5] == 3;
        } else if (d[i + 1] == UDESC_ENDPOINT && d[i] >= 7 && is_hid) {
            uint8_t addr = d[i + 2], attr = d[i + 3];
            if (verbose) printf("usb: interface %d endpoint 0x%02x attr 0x%02x size %d\n",
                                iface, addr, attr, d[i + 4] | (d[i + 5] << 8));
            if ((addr & 0x80) && (attr & 3) == 3 && bar->n < GM_SLOTS) {
                bar->iface[bar->n] = iface;
                bar->ep[bar->n] = addr;
                bar->n++;
            }
        }
    }
}

static int arm(usb_bar_t *bar, int i)
{
    struct usb_fs_endpoint *f = &bar->fs[i];
    bar->lens[i][0] = bar->req_len[i];
    f->ppBuffer = bar->bufs[i];
    f->pLength = bar->lens[i];
    f->nFrames = 1;
    f->aFrames = 0;
    f->status = 0;
    f->timeout = USB_FS_TIMEOUT_NONE;
    f->flags = USB_FS_FLAG_SINGLE_SHORT_OK | USB_FS_FLAG_MULTI_SHORT_OK;

    struct usb_fs_start st;
    memset(&st, 0, sizeof(st));
    st.ep_index = (uint8_t)i;
    if (ioctl(bar->fd, USB_FS_START, &st) != 0 && errno != EBUSY) return -1;
    bar->in_flight[i] = 1;
    return 0;
}

static int start(usb_bar_t *bar, int verbose)
{
    for (int i = 0; i < bar->n; i++) {
        int iface = bar->iface[i];
        int rc = ioctl(bar->fd, USB_IFACE_DRIVER_DETACH, &iface);
        if (verbose) printf("usb: detach interface %d rc=%d errno=%d\n", bar->iface[i], rc,
                            rc ? errno : 0);
    }

    struct usb_fs_init init;
    memset(&init, 0, sizeof(init));
    init.pEndpoints = bar->fs;
    init.ep_index_max = (uint8_t)bar->n;
    if (ioctl(bar->fd, USB_FS_INIT, &init) != 0) {
        printf("usb: USB_FS_INIT errno=%d\n", errno);
        return -1;
    }
    bar->inited = 1;

    for (int i = 0; i < bar->n; i++) {
        struct usb_fs_open op;
        memset(&op, 0, sizeof(op));
        op.ep_index = (uint8_t)i;
        op.ep_no = bar->ep[i];
        op.max_bufsize = REPORT_MAX;
        op.max_frames = 1;
        if (ioctl(bar->fd, USB_FS_OPEN, &op) != 0) {
            printf("usb: open endpoint 0x%02x errno=%d\n", bar->ep[i], errno);
            return -1;
        }
        bar->bufs[i][0] = bar->buf[i];
        bar->req_len[i] = op.max_packet_length && op.max_packet_length < REPORT_MAX
                              ? op.max_packet_length : REPORT_MAX;
        if (arm(bar, i) != 0) {
            printf("usb: start endpoint 0x%02x errno=%d\n", bar->ep[i], errno);
            return -1;
        }
    }
    return 0;
}

usb_bar_t *usb_bar_open(int verbose)
{
    for (int bus = 0; bus <= 7; bus++) {
        for (int dev = 1; dev <= 31; dev++) {
            char path[32];
            snprintf(path, sizeof(path), "/dev/ugen%d.%d", bus, dev);
            int fd = open(path, O_RDWR);
            if (fd < 0) continue;

            struct usb_device_descriptor dd;
            memset(&dd, 0, sizeof(dd));
            if (ioctl(fd, USB_GET_DEVICE_DESC, &dd) != 0) {
                if (verbose) printf("usb: %s descriptor errno=%d\n", path, errno);
                close(fd);
                continue;
            }
            unsigned vid = UGETW(dd.idVendor), pid = UGETW(dd.idProduct);
            if (verbose) printf("usb: %s %04x:%04x\n", path, vid, pid);
            if (vid != GM_VID || pid != GM_PID) {
                close(fd);
                continue;
            }

            usb_bar_t *bar = calloc(1, sizeof(*bar));
            if (!bar) {
                close(fd);
                return NULL;
            }
            bar->fd = fd;
            find_endpoints(bar, verbose);
            if (bar->n && start(bar, verbose) == 0) return bar;
            printf("usb: found the DolphinBar at %s but could not start it\n", path);
            usb_bar_close(bar);
            return NULL;
        }
    }
    return NULL;
}

int usb_bar_read(usb_bar_t *bar, int *slot, uint8_t *buf, size_t len, int timeout_ms)
{
    for (int waited_us = 0;; waited_us += 1000) {
        struct usb_fs_complete c;
        memset(&c, 0, sizeof(c));
        if (ioctl(bar->fd, USB_FS_COMPLETE, &c) == 0) {
            int i = c.ep_index;
            if (i >= bar->n) continue;
            bar->in_flight[i] = 0;
            struct usb_fs_endpoint *f = &bar->fs[i];
            size_t got = 0;
            if (f->status == 0 && f->aFrames > 0) {
                got = bar->lens[i][0];
                if (got > bar->req_len[i]) got = bar->req_len[i];
                if (got > len) got = len;
                memcpy(buf, bar->buf[i], got);
            }
            if (arm(bar, i) != 0) return -1;
            if (got) {
                *slot = i;
                return (int)got;
            }
        } else if (errno != EBUSY && errno != EINTR) {
            return -1;
        }
        if (waited_us >= timeout_ms * 1000) return 0;
        struct timespec ts = { 0, 1000000 };
        nanosleep(&ts, NULL);
    }
}

int usb_bar_write(usb_bar_t *bar, int slot, const uint8_t *data, size_t len)
{
    uint8_t tmp[32];
    if (slot >= bar->n || len > sizeof(tmp) || !len) return -1;
    memcpy(tmp, data, len);
    /* HID SET_REPORT, output report type 2 */
    return control(bar->fd, UT_WRITE_CLASS_INTERFACE, 0x09, (uint16_t)(0x0200 | data[0]),
                   (uint16_t)bar->iface[slot], tmp, (uint16_t)len);
}

void usb_bar_close(usb_bar_t *bar)
{
    if (!bar) return;
    for (int i = 0; bar->inited && i < bar->n; i++) {
        struct usb_fs_stop sp;
        memset(&sp, 0, sizeof(sp));
        sp.ep_index = (uint8_t)i;
        ioctl(bar->fd, USB_FS_STOP, &sp);
        struct usb_fs_close cl;
        memset(&cl, 0, sizeof(cl));
        cl.ep_index = (uint8_t)i;
        ioctl(bar->fd, USB_FS_CLOSE, &cl);
    }
    if (bar->inited) {
        struct usb_fs_uninit un;
        memset(&un, 0, sizeof(un));
        ioctl(bar->fd, USB_FS_UNINIT, &un);
    }
    close(bar->fd);
    free(bar);
}
