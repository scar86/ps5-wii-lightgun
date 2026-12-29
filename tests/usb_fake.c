/* Scripted DolphinBar for running main.c end to end: connect, aim, shoot, quit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/usb.h"
#include "../src/wiimote.h"

struct usb_bar {
    int reads;
};

static struct usb_bar BAR;
static int inits;
static int sleeping, woke_after;

usb_bar_t *usb_bar_open(int verbose)
{
    (void)verbose;
    return &BAR;
}

int usb_bar_read(usb_bar_t *bar, int *slot, uint8_t *buf, size_t len, int timeout_ms)
{
    (void)timeout_ms;
    int n = bar->reads++;
    *slot = 1;
    if (len < 18 || n > 600) return 0;
    usleep(10000);
    if (getenv("GM_FAKE_IDLE") && inits) { /* idle until asleep, press A, then quit */
        if (sleeping) {
            if (++woke_after != 50) return 0;
            sleeping = 0;
            memcpy(buf, "\x30\x00\x08", 3);
            return 3;
        }
        memset(buf, 0xFF, 18);
        buf[0] = 0x33;
        buf[1] = woke_after ? (WM_HOME | WM_PLUS | WM_MINUS) >> 8 : 0;
        buf[2] = woke_after ? (WM_HOME | WM_PLUS | WM_MINUS) & 0xFF : 0;
        return 18;
    }
    if (n == 0) { /* just connected: buttons only */
        memcpy(buf, "\x30\x00\x00", 3);
        return 3;
    }
    uint16_t b = n > 20 && n < 30 ? WM_B : 0;
    if (n > 40) b = WM_HOME | WM_PLUS | WM_MINUS; /* held until the program quits */
    memset(buf, 0xFF, 18);
    buf[0] = 0x33;
    buf[1] = b >> 8;
    buf[2] = b & 0xFF;
    const uint8_t ir[6] = { 0xB0, 0x80, 0x53, 0x50, 0x80, 0x63 }; /* (432,384) (592,384) */
    memcpy(buf + 6, ir, 6);
    return 18;
}

int usb_bar_write(usb_bar_t *bar, int slot, const uint8_t *data, size_t len)
{
    (void)bar;
    (void)slot;
    if (len == 3 && data[0] == 0x12 && data[1] == 0x04) printf("fake: setup #%d received\n", ++inits);
    if (len == 3 && data[0] == 0x12 && data[1] == 0x00) {
        printf("fake: camera off\n");
        sleeping = 1;
    }
    return 0;
}

void usb_bar_close(usb_bar_t *bar) { (void)bar; }
