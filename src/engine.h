/* Turns Wiimote reports into a mouse state and a pad state; handles calibration. */
#ifndef GM_ENGINE_H
#define GM_ENGINE_H

#include "config.h"
#include "pointer.h"

/* Calibration targets sit at least this far in from each edge of the game picture. */
#define CAL_INSET 0.08

typedef struct {
    double x, y; /* 0..1 screen position, held at the last value when off screen */
    int on_screen;
    uint32_t buttons; /* GM_MOUSE_* */
} mouse_state_t;

enum {
    GM_EVENT_NONE,
    GM_EVENT_CAL_START,  /* aim at the corner in engine.cal_corner */
    GM_EVENT_CAL_CORNER, /* corner stored; aim at the next one */
    GM_EVENT_CAL_VERIFY, /* all four stored: try it, then + saves, - redoes, A discards */
    GM_EVENT_CAL_SHOT,   /* a test shot while verifying */
    GM_EVENT_CAL_DONE,   /* new calibration in engine.cal */
    GM_EVENT_CAL_FAILED,
    GM_EVENT_CAL_CANCEL,
    GM_EVENT_PROFILE,    /* cfg.active changed */
    GM_EVENT_PAD_TOGGLE, /* pad_on changed: plug or unplug the virtual controller */
    GM_EVENT_QUIT,
};

typedef struct {
    gm_config_t cfg;
    homography_t cal;
    one_euro_t fx, fy;
    bar_t bar;
    double seen_at; /* when the bar was last seen */
    uint16_t prev_buttons;
    int calibrating, cal_corner, verifying;
    unsigned shots;      /* test shots fired while verifying */
    homography_t cal_prev; /* restored if the new calibration is discarded */
    double target[4];    /* calibration targets in picture coordinates: left, top, right, bottom */
    double page[4];      /* canvas fraction = page[0] * u + page[1], page[2] * v + page[3] */
    int pad_on;          /* the user wants the virtual controller plugged in */
    uint16_t swallow;    /* buttons used by a shortcut, ignored until released */
    double cal_src[4][2];
    double combo_since; /* when the current hold combo started */
    int combo;          /* which combo is held, and whether it already fired */
    int combo_fired;
    mouse_state_t mouse;
    pad_state_t pad;
} engine_t;

/* Prepares an engine; cfg is copied. */
void engine_init(engine_t *e, const gm_config_t *cfg);

/* Processes one parsed report at time t (seconds) and returns a GM_EVENT_*. */
int engine_step(engine_t *e, const wm_report_t *r, double t);

/* Releases every button and centres the sticks. */
void engine_neutral(engine_t *e);

#endif
