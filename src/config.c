/* Ini parsing and defaults. */
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "wiimote.h"

const uint16_t gm_wm_bits[GM_WM_BUTTONS] = {
    WM_A, WM_B, WM_ONE, WM_TWO, WM_PLUS, WM_MINUS, WM_HOME, WM_UP, WM_DOWN, WM_LEFT, WM_RIGHT,
};
static const char *const WM_NAMES[GM_WM_BUTTONS] = {
    "a", "b", "one", "two", "plus", "minus", "home", "up", "down", "left", "right",
};

static const struct {
    const char *name;
    uint32_t bit;
} PAD_NAMES[] = {
    { "none", 0 },                  { "cross", PAD_BUTTON_CROSS },
    { "circle", PAD_BUTTON_CIRCLE }, { "square", PAD_BUTTON_SQUARE },
    { "triangle", PAD_BUTTON_TRIANGLE }, { "l1", PAD_BUTTON_L1 },
    { "r1", PAD_BUTTON_R1 },        { "l2", PAD_BUTTON_L2 },
    { "r2", PAD_BUTTON_R2 },        { "l3", PAD_BUTTON_L3 },
    { "r3", PAD_BUTTON_R3 },        { "options", PAD_BUTTON_OPTIONS },
    { "create", PAD_BUTTON_CREATE }, { "ps", PAD_BUTTON_PS },
    { "touchpad", PAD_BUTTON_TOUCHPAD }, { "up", PAD_BUTTON_UP },
    { "down", PAD_BUTTON_DOWN },    { "left", PAD_BUTTON_LEFT },
    { "right", PAD_BUTTON_RIGHT },
};

void config_defaults(gm_config_t *c)
{
    memset(c, 0, sizeof(*c));
    c->vpad = 1;
    c->offscreen_reload = 1;
    c->idle_minutes = 5;
    c->min_cutoff = 1.0;
    c->beta = 0.01;
    c->picture = 4.0 / 3.0;
    c->window[0] = 190; /* measured on firmware 14.42 */
    c->window[1] = 225;
    c->window[2] = 1540;
    c->window[3] = 700;
    c->calibration_page = 1;
    c->web_port = 8377;
    strcpy(c->udp_host, "127.0.0.1");
    c->udp_port = 5566;

    /* order: a b one two plus minus home up down left right */
    const uint32_t gun[GM_WM_BUTTONS] = {
        PAD_BUTTON_L2, PAD_BUTTON_R2, PAD_BUTTON_R1, PAD_BUTTON_CROSS,
        PAD_BUTTON_OPTIONS, PAD_BUTTON_CREATE, 0, PAD_BUTTON_UP,
        PAD_BUTTON_DOWN, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT,
    };
    const uint32_t media[GM_WM_BUTTONS] = {
        PAD_BUTTON_CROSS, PAD_BUTTON_CIRCLE, PAD_BUTTON_SQUARE, PAD_BUTTON_TRIANGLE,
        PAD_BUTTON_OPTIONS, PAD_BUTTON_CREATE, 0, PAD_BUTTON_UP,
        PAD_BUTTON_DOWN, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT,
    };
    for (int p = 0; p < GM_PROFILES; p++) {
        c->profile[p].mouse[0] = GM_MOUSE_RIGHT; /* a */
        c->profile[p].mouse[1] = GM_MOUSE_LEFT;  /* b */
        c->profile[p].mouse[2] = GM_MOUSE_MIDDLE; /* one */
    }
    memcpy(c->profile[GM_PROFILE_GUN].pad, gun, sizeof(gun));
    memcpy(c->profile[GM_PROFILE_MEDIA].pad, media, sizeof(media));
    c->profile[GM_PROFILE_GUN].stick = GM_STICK_LEFT;
    c->profile[GM_PROFILE_MEDIA].stick = GM_STICK_NONE;
}

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && strchr(" \t\r\n", s[n - 1])) s[--n] = 0;
    size_t skip = strspn(s, " \t");
    memmove(s, s + skip, n - skip + 1);
}

static int wm_index(const char *name)
{
    for (int i = 0; i < GM_WM_BUTTONS; i++)
        if (!strcasecmp(name, WM_NAMES[i])) return i;
    return -1;
}

static int option(gm_config_t *c, const char *key, const char *val)
{
    if (!strcmp(key, "profile")) c->active = !strcasecmp(val, "media") ? GM_PROFILE_MEDIA : GM_PROFILE_GUN;
    else if (!strcmp(key, "vpad")) c->vpad = atoi(val) != 0;
    else if (!strcmp(key, "offscreen_reload")) c->offscreen_reload = atoi(val) != 0;
    else if (!strcmp(key, "vpad_start")) c->vpad_start = atoi(val) != 0;
    else if (!strcmp(key, "calibration_page")) c->calibration_page = atoi(val) != 0;
    else if (!strcmp(key, "web_port")) c->web_port = atoi(val);
    else if (!strcmp(key, "window")) {
        double w[4];
        if (sscanf(val, "%lf , %lf , %lf , %lf", &w[0], &w[1], &w[2], &w[3]) != 4 || w[2] <= 0 || w[3] <= 0)
            return -1;
        memcpy(c->window, w, sizeof(w));
    } else if (!strcmp(key, "picture")) {
        if (!strcmp(val, "4:3")) c->picture = 4.0 / 3.0;
        else if (!strcmp(val, "16:9")) c->picture = 16.0 / 9.0;
        else return -1;
    }
    else if (!strcmp(key, "idle_minutes")) c->idle_minutes = atof(val);
    else if (!strcmp(key, "min_cutoff")) c->min_cutoff = atof(val);
    else if (!strcmp(key, "beta")) c->beta = atof(val);
    else if (!strcmp(key, "udp_host")) snprintf(c->udp_host, sizeof(c->udp_host), "%s", val);
    else if (!strcmp(key, "udp_port")) c->udp_port = atoi(val);
    else return -1;
    return 0;
}

int config_line(gm_config_t *c, char *section, const char *line)
{
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", line);
    char *comment = strpbrk(buf, "#;");
    if (comment) *comment = 0;
    trim(buf);
    if (!buf[0]) return 0;

    if (buf[0] == '[') {
        char *end = strchr(buf, ']');
        if (!end) return -1;
        *end = 0;
        snprintf(section, 32, "%s", buf + 1);
        return 0;
    }
    char *eq = strchr(buf, '=');
    if (!eq) return -1;
    *eq = 0;
    char *key = buf, *val = eq + 1;
    trim(key);
    trim(val);

    if (!strcmp(section, "options")) return option(c, key, val);

    gm_profile_t *p;
    if (!strncmp(section, "gun", 3)) p = &c->profile[GM_PROFILE_GUN];
    else if (!strncmp(section, "media", 5)) p = &c->profile[GM_PROFILE_MEDIA];
    else return -1;

    const char *kind = strchr(section, '.');
    if (!kind) return -1;
    if (!strcmp(kind, ".pad") && !strcmp(key, "stick")) {
        p->stick = !strcasecmp(val, "left") ? GM_STICK_LEFT
                   : !strcasecmp(val, "right") ? GM_STICK_RIGHT : GM_STICK_NONE;
        return 0;
    }
    int i = wm_index(key);
    if (i < 0) return -1;
    if (!strcmp(kind, ".pad")) {
        for (size_t n = 0; n < sizeof(PAD_NAMES) / sizeof(PAD_NAMES[0]); n++) {
            if (!strcasecmp(val, PAD_NAMES[n].name)) {
                p->pad[i] = PAD_NAMES[n].bit;
                return 0;
            }
        }
        return -1;
    }
    if (!strcmp(kind, ".mouse")) {
        if (!strcasecmp(val, "left")) p->mouse[i] = GM_MOUSE_LEFT;
        else if (!strcasecmp(val, "right")) p->mouse[i] = GM_MOUSE_RIGHT;
        else if (!strcasecmp(val, "middle")) p->mouse[i] = GM_MOUSE_MIDDLE;
        else if (!strcasecmp(val, "none")) p->mouse[i] = 0;
        else return -1;
        return 0;
    }
    return -1;
}

int config_load(gm_config_t *c, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[160], section[32] = "options";
    while (fgets(line, sizeof(line), f))
        if (config_line(c, section, line) != 0) printf("config: ignored line: %s", line);
    fclose(f);
    return 0;
}
