/* DolphinBar over /dev/hidraw, to run the same core on a PC. */
#include "usb.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct usb_bar {
    int fd[GM_SLOTS];
    int n;
    int next;
};

usb_bar_t *usb_bar_open(int verbose)
{
    usb_bar_t *bar = calloc(1, sizeof(*bar));
    if (!bar) return NULL;

    for (int i = 0; i < 64 && bar->n < GM_SLOTS; i++) {
        char path[80], text[512];
        snprintf(path, sizeof(path), "/sys/class/hidraw/hidraw%d/device/uevent", i);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        size_t n = fread(text, 1, sizeof(text) - 1, f);
        fclose(f);
        text[n] = 0;
        if (!strstr(text, "0000057E:00000306")) continue;

        snprintf(path, sizeof(path), "/dev/hidraw%d", i);
        int fd = open(path, O_RDWR | O_NONBLOCK);
        if (verbose) printf("usb: %s %s\n", path, fd < 0 ? strerror(errno) : "open");
        if (fd >= 0) bar->fd[bar->n++] = fd;
    }
    if (!bar->n) {
        free(bar);
        return NULL;
    }
    return bar;
}

int usb_bar_read(usb_bar_t *bar, int *slot, uint8_t *buf, size_t len, int timeout_ms)
{
    struct pollfd p[GM_SLOTS];
    for (int i = 0; i < bar->n; i++) p[i] = (struct pollfd){ bar->fd[i], POLLIN, 0 };
    int r = poll(p, bar->n, timeout_ms);
    if (r < 0) return errno == EINTR ? 0 : -1;

    for (int k = 0; k < bar->n; k++) {
        int i = (bar->next + k) % bar->n;
        if (p[i].revents & (POLLERR | POLLHUP)) return -1;
        if (!(p[i].revents & POLLIN)) continue;
        ssize_t n = read(bar->fd[i], buf, len);
        if (n < 0 && errno != EAGAIN) return -1;
        if (n <= 0) continue;
        bar->next = i + 1;
        *slot = i;
        return (int)n;
    }
    return 0;
}

int usb_bar_write(usb_bar_t *bar, int slot, const uint8_t *data, size_t len)
{
    if (slot >= bar->n) return -1;
    return write(bar->fd[slot], data, len) == (ssize_t)len ? 0 : -1;
}

void usb_bar_close(usb_bar_t *bar)
{
    if (!bar) return;
    for (int i = 0; i < bar->n; i++) close(bar->fd[i]);
    free(bar);
}
