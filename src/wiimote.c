/* Wiimote HID protocol; same sequence and offsets as ir_probe.py in this repo. */
#include "wiimote.h"

#include <string.h>

/* 0x16 register write: flags, 3-byte address, length, 16 data bytes (22 total). */
#define REG(addr_hi, addr_lo, n, wait, ...) \
    { 22, wait, { 0x16, 0x04, 0xB0, addr_hi, addr_lo, n, __VA_ARGS__ } }

static const wm_output_t INIT[] = {
    { 2, 0, { 0x11, 0x10 } },  /* player 1 LED */
    { 2, 0, { 0x13, 0x04 } },  /* IR pixel clock */
    { 2, 50, { 0x1A, 0x04 } }, /* IR logic */
    REG(0x00, 0x30, 1, 20, 0x08),
    REG(0x00, 0x00, 9, 20, 0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0xAA, 0x00, 0x64),
    REG(0x00, 0x1A, 2, 20, 0x63, 0x03),
    REG(0x00, 0x33, 1, 20, 0x03),
    REG(0x00, 0x30, 1, 20, 0x08),
    { 3, 0, { 0x12, 0x04, WM_REPORT_EXT_IR } },
};

/* Buttons are still reported when they change, which is what wakes it up. */
static const wm_output_t SLEEP[] = {
    { 3, 0, { 0x12, 0x00, 0x30 } }, /* buttons only, on change */
    { 2, 0, { 0x13, 0x00 } },       /* IR pixel clock off */
    { 2, 0, { 0x1A, 0x00 } },       /* IR logic off */
    { 2, 0, { 0x11, 0x00 } },       /* LEDs off */
};

const wm_output_t *wm_sleep_sequence(size_t *count)
{
    *count = sizeof(SLEEP) / sizeof(SLEEP[0]);
    return SLEEP;
}

const wm_output_t *wm_init_sequence(size_t *count)
{
    *count = sizeof(INIT) / sizeof(INIT[0]);
    return INIT;
}

int wm_parse(const uint8_t *buf, size_t len, wm_report_t *out)
{
    if (len < 18 || buf[0] != WM_REPORT_EXT_IR) return -1;

    memset(out, 0, sizeof(*out));
    out->buttons = (uint16_t)(((buf[1] << 8) | buf[2]) & WM_BUTTON_MASK);

    /* bytes 3..5 are the accelerometer; IR starts at 6 */
    for (int i = 0; i < 4; i++) {
        const uint8_t *p = buf + 6 + i * 3;
        int x = p[0] | ((p[2] & 0x30) << 4);
        int y = p[1] | ((p[2] & 0xC0) << 2);
        if (x == 0x3FF && y == 0x3FF) continue;
        out->ir[i] = (wm_point_t){ 1, x, y, p[2] & 0x0F };
    }
    return 0;
}
