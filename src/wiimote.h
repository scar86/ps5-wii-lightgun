/* Wiimote HID protocol: report parsing and the IR camera setup sequence (WiiBrew). */
#ifndef GM_WIIMOTE_H
#define GM_WIIMOTE_H

#include <stddef.h>
#include <stdint.h>

#define WM_REPORT_STATUS 0x20
#define WM_REPORT_EXT_IR 0x33

/* Buttons as (byte1 << 8 | byte2) of any input report. */
#define WM_LEFT  0x0100
#define WM_RIGHT 0x0200
#define WM_DOWN  0x0400
#define WM_UP    0x0800
#define WM_PLUS  0x1000
#define WM_TWO   0x0001
#define WM_ONE   0x0002
#define WM_B     0x0004
#define WM_A     0x0008
#define WM_MINUS 0x0010
#define WM_HOME  0x0080
#define WM_BUTTON_MASK 0x1F9F

typedef struct {
    int visible;
    int x, y, size;
} wm_point_t;

typedef struct {
    uint16_t buttons;
    wm_point_t ir[4];
} wm_report_t;

/* One output report of the setup sequence, and how long to wait after it. */
typedef struct {
    uint8_t len;
    uint8_t wait_ms;
    uint8_t data[22];
} wm_output_t;

/* Parses a 0x33 input report; returns 0 on success, -1 if it is something else. */
int wm_parse(const uint8_t *buf, size_t len, wm_report_t *out);

/* Returns the setup sequence that enables the IR camera and selects report 0x33. */
const wm_output_t *wm_init_sequence(size_t *count);

/* Returns the reports that stop the camera, the streaming and the player LED. */
const wm_output_t *wm_sleep_sequence(size_t *count);

#endif
