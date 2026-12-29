/*
 * Outputs. The /dev/hid virtual pad interface was found by FGG-XSense and is
 * laid out here as in mkb-global (GPL-3.0-or-later, rbalage).
 */
#include "output.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

static int g_sock = -1;
static struct sockaddr_in g_dest;

#ifdef __PROSPERO__
typedef struct {
    char unused[45];
    char message[3075];
} notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
#endif

void out_notify(const char *fmt, ...)
{
    char msg[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    printf("ps5-wii-lightgun: %s\n", msg);
    fflush(stdout);
#ifdef __PROSPERO__
    static notify_request_t req;
    memset(&req, 0, sizeof(req));
    snprintf(req.message, sizeof(req.message), "Wii Lightgun: %s", msg);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
#endif
}

int out_stream_open(const char *host, int port)
{
    memset(&g_dest, 0, sizeof(g_dest));
    g_dest.sin_family = AF_INET;
    g_dest.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, host, &g_dest.sin_addr) != 1) return -1;
    g_sock = socket(AF_INET, SOCK_DGRAM, 0);
    return g_sock < 0 ? -1 : 0;
}

void out_stream_send(const mouse_state_t *m)
{
    if (g_sock < 0) return;
    char pkt[64];
    int n = snprintf(pkt, sizeof(pkt), "GM1 %d %d %u %d\n", (int)(m->x * 65535 + 0.5),
                     (int)(m->y * 65535 + 0.5), m->buttons, m->on_screen);
    sendto(g_sock, pkt, (size_t)n, MSG_DONTWAIT, (struct sockaddr *)&g_dest, sizeof(g_dest));
}

#ifdef __PROSPERO__
#define HID_ADD_DEVICE  0xC018482AUL
#define HID_INSERT_DATA 0x8018482CUL
#define HID_DEL_DEVICE  0x80104850UL

typedef struct {
    uint32_t cmd;
    uint32_t reserved;
    void *data;
    void *out;
} hid_request_t;

typedef struct {
    uint8_t cmd;
    uint8_t pad[7];
    uint32_t handle;
    uint32_t pad2;
} hid_del_request_t;

typedef struct __attribute__((packed)) {
    uint8_t reserved0[0x0C];
    uint32_t buttons;
    uint8_t left_x, left_y, right_x, right_y, l2, r2;
    uint8_t reserved1;
    uint8_t active;
    uint8_t reserved2[0x60];
    float orient[4];
    float motion_rest[4];
    uint8_t reserved3[0x08];
} vpad_report_t;

_Static_assert(sizeof(vpad_report_t) == 0xA0, "kernel expects 0xA0 bytes");

int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(int32_t *);

static int g_hid = -1;
static int32_t g_handle = -1;
static vpad_report_t g_report;

int out_pad_open(void)
{
    int32_t user = -1;
    sceUserServiceInitialize(NULL);
    if (sceUserServiceGetForegroundUser(&user) != 0 || user < 0) user = 1;

    g_hid = open("/dev/hid", O_RDWR);
    if (g_hid < 0) {
        printf("ps5-wii-lightgun: open /dev/hid errno=%d\n", errno);
        return -1;
    }
    uint8_t desc[168];
    memset(desc, 0, sizeof(desc));
    desc[0x00] = 3; /* protocol */
    memcpy(desc + 0x1C, &user, sizeof(user));
    desc[0x20] = 1; /* class: pad */

    hid_request_t req = { .cmd = 3 /* add */, .data = desc, .out = &g_handle };
    if (ioctl(g_hid, HID_ADD_DEVICE, &req) != 0 || g_handle < 0) {
        printf("ps5-wii-lightgun: HID_ADD_DEVICE errno=%d handle=%d\n", errno, g_handle);
        close(g_hid);
        g_hid = -1;
        return -1;
    }
    memset(&g_report, 0, sizeof(g_report));
    g_report.active = 1;
    g_report.orient[3] = 1.0f;
    return 0;
}

void out_pad_send(const pad_state_t *p)
{
    if (g_hid < 0) return;
    g_report.buttons = p->buttons;
    g_report.left_x = p->left_x;
    g_report.left_y = p->left_y;
    g_report.right_x = p->right_x;
    g_report.right_y = p->right_y;
    g_report.l2 = p->l2;
    g_report.r2 = p->r2;
    hid_request_t req = { .cmd = (uint32_t)g_handle, .data = &g_report };
    ioctl(g_hid, HID_INSERT_DATA, &req);
}

void out_pad_close(void)
{
    if (g_hid < 0) return;
    hid_del_request_t req = { .cmd = 5 /* delete */, .handle = (uint32_t)g_handle };
    if (ioctl(g_hid, HID_DEL_DEVICE, &req) != 0)
        printf("ps5-wii-lightgun: HID_DEL_DEVICE errno=%d (a reboot removes the pad)\n", errno);
    close(g_hid);
    g_hid = -1;
}

int sceSystemServiceLaunchWebBrowser(const char *, void *);

void out_open_browser(const char *url)
{
    sceUserServiceInitialize(NULL);
    int rc = sceSystemServiceLaunchWebBrowser(url, NULL);
    if (rc != 0) out_notify("could not open the browser (0x%x): open %s", rc, url);
}
#else
/* On a PC the pad is only pretended, so the on/off flow can be tested. */
int out_pad_open(void) { return 0; }
void out_pad_send(const pad_state_t *p) { (void)p; }
void out_pad_close(void) {}
void out_open_browser(const char *url) { printf("ps5-wii-lightgun: browser %s\n", url); }
#endif

void out_close(void)
{
    out_pad_close();
    if (g_sock >= 0) close(g_sock);
    g_sock = -1;
}
