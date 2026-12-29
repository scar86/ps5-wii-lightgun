/* Options and per-profile button maps, read from an ini file. */
#ifndef GM_CONFIG_H
#define GM_CONFIG_H

#include <stdint.h>

#include "pad.h"

#define GM_WM_BUTTONS 11
#define GM_PROFILES 2

#define GM_MOUSE_LEFT   0x1u
#define GM_MOUSE_RIGHT  0x2u
#define GM_MOUSE_MIDDLE 0x4u

enum { GM_STICK_NONE, GM_STICK_LEFT, GM_STICK_RIGHT };
enum { GM_PROFILE_GUN, GM_PROFILE_MEDIA };

typedef struct {
    uint32_t pad[GM_WM_BUTTONS]; /* PAD_BUTTON_* per Wiimote button */
    uint32_t mouse[GM_WM_BUTTONS]; /* GM_MOUSE_* per Wiimote button */
    int stick;                     /* GM_STICK_*: stick that follows the pointer */
} gm_profile_t;

typedef struct {
    gm_profile_t profile[GM_PROFILES];
    int active;
    int vpad;            /* register a virtual DualSense */
    int offscreen_reload; /* trigger while off screen clicks right instead */
    int vpad_start;       /* plug the virtual controller in at start, not on Home+A */
    double picture;       /* width / height of the game picture to calibrate on */
    double window[4];     /* the browser page on a 1920x1080 screen: x, y, width, height */
    int calibration_page; /* open the on-screen calibration page in the browser */
    int web_port;         /* loopback port of that page */
    double idle_minutes; /* camera off after this long without a button; 0 = never */
    double min_cutoff, beta;
    char udp_host[64];
    int udp_port;
} gm_config_t;

/* Wiimote button bit for index 0..GM_WM_BUTTONS-1. */
extern const uint16_t gm_wm_bits[GM_WM_BUTTONS];

/* Fills in the built-in defaults. */
void config_defaults(gm_config_t *c);

/* Applies one ini line; section carries over between calls. Returns -1 if not understood. */
int config_line(gm_config_t *c, char *section, const char *line);

/* Loads a file over the current values; returns -1 if it cannot be opened. */
int config_load(gm_config_t *c, const char *path);

#endif
