/* Report → mouse/pad state, hold combos and the on-console calibration flow. */
#include "engine.h"

#include <string.h>

#define HOLD_S 2.0
#define OFFSCREEN_MARGIN 0.03

enum { COMBO_NONE, COMBO_CALIBRATE, COMBO_QUIT };

void engine_neutral(engine_t *e)
{
    e->mouse.buttons = 0;
    memset(&e->pad, 0, sizeof(e->pad));
    e->pad.left_x = e->pad.left_y = e->pad.right_x = e->pad.right_y = 128;
}

static double larger(double a, double b) { return a > b ? a : b; }
static double smaller(double a, double b) { return a < b ? a : b; }

/* Where the calibration page can draw, relative to the game picture, both on 1920x1080. */
static void place_targets(engine_t *e)
{
    const double pw = smaller(1920.0, 1080.0 * e->cfg.picture), ph = pw / e->cfg.picture;
    const double px = (1920.0 - pw) / 2, py = (1080.0 - ph) / 2;
    const double *w = e->cfg.window;
    e->target[0] = (larger(px + CAL_INSET * pw, w[0] + 0.04 * w[2]) - px) / pw;
    e->target[1] = (larger(py + CAL_INSET * ph, w[1] + 0.1 * w[3]) - py) / ph;
    e->target[2] = (smaller(px + (1 - CAL_INSET) * pw, w[0] + 0.96 * w[2]) - px) / pw;
    e->target[3] = (smaller(py + (1 - CAL_INSET) * ph, w[1] + 0.9 * w[3]) - py) / ph;
    e->page[0] = pw / w[2];
    e->page[1] = (px - w[0]) / w[2];
    e->page[2] = ph / w[3];
    e->page[3] = (py - w[1]) / w[3];
}

void engine_init(engine_t *e, const gm_config_t *cfg)
{
    memset(e, 0, sizeof(*e));
    e->cfg = *cfg;
    e->mouse.x = e->mouse.y = 0.5;
    place_targets(e);
    euro_init(&e->fx, cfg->min_cutoff, cfg->beta);
    euro_init(&e->fy, cfg->min_cutoff, cfg->beta);
    engine_neutral(e);
}

static uint8_t axis(double v)
{
    double s = 128.0 + (v - 0.5) * 2.0 * 127.0;
    return s < 0 ? 0 : s > 255 ? 255 : (uint8_t)(s + 0.5);
}

static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static int held_combo(uint16_t b)
{
    if ((b & (WM_PLUS | WM_MINUS)) != (WM_PLUS | WM_MINUS)) return COMBO_NONE;
    return (b & WM_HOME) ? COMBO_QUIT : COMBO_CALIBRATE;
}

static int calibrate_step(engine_t *e, uint16_t pressed, int seen, double x, double y)
{
    if (pressed & WM_A) {
        e->calibrating = 0;
        return GM_EVENT_CAL_CANCEL;
    }
    if (!(pressed & WM_B) || !seen) return GM_EVENT_NONE;

    e->cal_src[e->cal_corner][0] = x;
    e->cal_src[e->cal_corner][1] = y;
    if (++e->cal_corner < 4) return GM_EVENT_CAL_CORNER;

    e->calibrating = 0;
    homography_t fit;
    if (homography_fit(&fit, e->cal_src) != 0) return GM_EVENT_CAL_FAILED;
    /* The fit maps the four targets to 0..1; move that to where they are on the picture. */
    const double *t = e->target;
    for (int i = 0; i < 3; i++) {
        fit.h[i] = (t[2] - t[0]) * fit.h[i] + t[0] * fit.h[6 + i];
        fit.h[3 + i] = (t[3] - t[1]) * fit.h[3 + i] + t[1] * fit.h[6 + i];
    }
    e->cal_prev = e->cal;
    e->cal = fit;
    e->verifying = 1;
    return GM_EVENT_CAL_VERIFY;
}

static void calibrate_start(engine_t *e)
{
    e->calibrating = 1;
    e->cal_corner = 0;
}

static int verify_step(engine_t *e, uint16_t pressed)
{
    if (pressed & (WM_A | WM_MINUS)) { /* A discards, - redoes: both drop the new fit */
        e->cal = e->cal_prev;
        e->verifying = 0;
        if (pressed & WM_A) return GM_EVENT_CAL_CANCEL;
        calibrate_start(e);
        return GM_EVENT_CAL_START;
    }
    if (pressed & WM_PLUS) {
        e->verifying = 0;
        return GM_EVENT_CAL_DONE;
    }
    if (pressed & WM_B) {
        e->shots++;
        return GM_EVENT_CAL_SHOT;
    }
    return GM_EVENT_NONE;
}

int engine_step(engine_t *e, const wm_report_t *r, double t)
{
    uint16_t b = r->buttons;
    uint16_t pressed = (uint16_t)(b & ~e->prev_buttons);
    e->prev_buttons = b;
    e->swallow &= b;

    double x = 0, y = 0;
    if (t - e->seen_at > 0.5) e->bar.primed = 0; /* lost for a while: look afresh */
    int seen = pointer_bar(&e->bar, r->ir, &x, &y) == 0;
    if (seen) e->seen_at = t;
    if (seen) {
        x = euro_filter(&e->fx, x, t);
        y = euro_filter(&e->fy, y, t);
        double u, v;
        pointer_map(&e->cal, x, y, &u, &v);
        e->mouse.on_screen = u >= -OFFSCREEN_MARGIN && u <= 1 + OFFSCREEN_MARGIN &&
                             v >= -OFFSCREEN_MARGIN && v <= 1 + OFFSCREEN_MARGIN;
        e->mouse.x = clamp01(u);
        e->mouse.y = clamp01(v);
    } else {
        e->mouse.on_screen = 0;
    }
    engine_neutral(e);

    int combo = held_combo(b);
    if (combo != e->combo) {
        e->combo = combo;
        e->combo_since = t;
        e->combo_fired = 0;
    }
    if (combo != COMBO_NONE) { /* nothing reaches the console while a combo is held */
        if (!e->combo_fired && t - e->combo_since >= HOLD_S) {
            e->combo_fired = 1;
            if (combo == COMBO_QUIT) return GM_EVENT_QUIT;
            if (e->verifying) e->cal = e->cal_prev;
            e->verifying = 0;
            calibrate_start(e);
            return GM_EVENT_CAL_START;
        }
        return GM_EVENT_NONE;
    }
    if (e->calibrating) return calibrate_step(e, pressed, seen, x, y);
    if (e->verifying) return verify_step(e, pressed);

    if (b & WM_HOME) { /* Home+A = controller, Home+One = gun profile, Home+Two = media */
        if ((pressed & WM_A) && e->cfg.vpad) {
            e->swallow |= WM_A;
            e->pad_on = !e->pad_on;
            return GM_EVENT_PAD_TOGGLE;
        }
        int want = (pressed & WM_ONE) ? GM_PROFILE_GUN : (pressed & WM_TWO) ? GM_PROFILE_MEDIA : -1;
        if (want >= 0) {
            e->cfg.active = want;
            return GM_EVENT_PROFILE;
        }
        if (b & (WM_ONE | WM_TWO | WM_A)) return GM_EVENT_NONE;
    }
    b &= (uint16_t)~e->swallow;

    const gm_profile_t *p = &e->cfg.profile[e->cfg.active];
    for (int i = 0; i < GM_WM_BUTTONS; i++) {
        if (!(b & gm_wm_bits[i])) continue;
        e->pad.buttons |= p->pad[i];
        e->mouse.buttons |= p->mouse[i];
    }
    if (e->cfg.offscreen_reload && e->cfg.active == GM_PROFILE_GUN && !e->mouse.on_screen &&
        (e->mouse.buttons & GM_MOUSE_LEFT)) {
        e->mouse.buttons = (e->mouse.buttons & ~GM_MOUSE_LEFT) | GM_MOUSE_RIGHT;
        e->pad.buttons = (e->pad.buttons & ~PAD_BUTTON_R2) | PAD_BUTTON_L2;
    }
    if (e->pad.buttons & PAD_BUTTON_L2) e->pad.l2 = 255;
    if (e->pad.buttons & PAD_BUTTON_R2) e->pad.r2 = 255;

    if (p->stick == GM_STICK_LEFT) {
        e->pad.left_x = axis(e->mouse.x);
        e->pad.left_y = axis(e->mouse.y);
    } else if (p->stick == GM_STICK_RIGHT) {
        e->pad.right_x = axis(e->mouse.x);
        e->pad.right_y = axis(e->mouse.y);
    }
    return GM_EVENT_NONE;
}
