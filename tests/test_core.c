/* Host tests for the portable core. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/engine.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* Builds a 0x33 report with two IR points around (cx, cy). */
static void make_report(uint8_t *buf, uint16_t buttons, int cx, int cy, int visible)
{
    memset(buf, 0xFF, 18);
    buf[0] = 0x33;
    buf[1] = buttons >> 8;
    buf[2] = buttons & 0xFF;
    for (int i = 0; visible && i < 2; i++) {
        int x = cx + (i ? 80 : -80), y = cy;
        uint8_t *p = buf + 6 + i * 3;
        p[0] = x & 0xFF;
        p[1] = y & 0xFF;
        p[2] = (uint8_t)(((x >> 8) << 4) | ((y >> 8) << 6) | 3);
    }
}

static int step(engine_t *e, uint16_t buttons, int cx, int cy, int visible, double t)
{
    uint8_t buf[18];
    wm_report_t r;
    make_report(buf, buttons, cx, cy, visible);
    CHECK(wm_parse(buf, sizeof(buf), &r) == 0);
    return engine_step(e, &r, t);
}

static void test_parse(void)
{
    uint8_t buf[18];
    wm_report_t r;
    make_report(buf, WM_B | WM_UP, 600, 400, 1);
    CHECK(wm_parse(buf, sizeof(buf), &r) == 0);
    CHECK(r.buttons == (WM_B | WM_UP));
    CHECK(r.ir[0].visible && r.ir[0].x == 520 && r.ir[0].y == 400);
    CHECK(r.ir[1].visible && r.ir[1].x == 680);
    CHECK(!r.ir[2].visible && !r.ir[3].visible);
    double x, y;
    bar_t bar = { 0 };
    CHECK(pointer_bar(&bar, r.ir, &x, &y) == 0 && x == 600 && y == 400);
    CHECK(wm_parse(buf, 10, &r) == -1);
    buf[0] = 0x30;
    CHECK(wm_parse(buf, sizeof(buf), &r) == -1);
}

/* Points of a bar centred at (cx, cy), rolled about the camera centre. */
static void rolled(wm_point_t ir[4], double cx, double cy, double roll)
{
    memset(ir, 0, 4 * sizeof(ir[0]));
    for (int i = 0; i < 2; i++) {
        double dx = cx + (i ? 130 : -130) - 512, dy = cy - 384;
        ir[i] = (wm_point_t){ 1, (int)lround(512 + dx * cos(roll) - dy * sin(roll)),
                              (int)lround(384 + dx * sin(roll) + dy * cos(roll)), 3 };
    }
}

static void test_bar(void)
{
    wm_point_t ir[4];
    double x, y;
    for (double roll = -1.0; roll <= 1.0; roll += 0.25) {
        bar_t bar = { 0 };
        rolled(ir, 650, 250, roll);
        CHECK(pointer_bar(&bar, ir, &x, &y) == 0 && fabs(x - 650) < 2 && fabs(y - 250) < 2);
    }
    /* a stray light far from the bar must not take over */
    bar_t bar = { 0 };
    rolled(ir, 512, 384, 0);
    CHECK(pointer_bar(&bar, ir, &x, &y) == 0);
    ir[2] = (wm_point_t){ 1, 60, 700, 2 };
    CHECK(pointer_bar(&bar, ir, &x, &y) == 0 && fabs(x - 512) < 2 && fabs(y - 384) < 2);
    bar_t fresh = { 0 };
    CHECK(pointer_bar(&fresh, ir, &x, &y) == 0 && fabs(x - 512) < 2);
    ir[0].visible = ir[2].visible = 0;
    CHECK(pointer_bar(&bar, ir, &x, &y) == -1);
}

static void test_homography(void)
{
    /* a tilted, mirrored quad like a real camera view */
    const double src[4][2] = { { 800, 200 }, { 250, 230 }, { 280, 560 }, { 780, 590 } };
    const double want[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    homography_t h;
    CHECK(homography_fit(&h, src) == 0);
    for (int i = 0; i < 4; i++) {
        double u, v;
        pointer_map(&h, src[i][0], src[i][1], &u, &v);
        CHECK(fabs(u - want[i][0]) < 1e-9 && fabs(v - want[i][1]) < 1e-9);
    }
    /* any capture order gives the same fit */
    const double mixed[4][2] = { { 780, 590 }, { 250, 230 }, { 800, 200 }, { 280, 560 } };
    homography_t h2;
    CHECK(homography_fit(&h2, mixed) == 0);
    for (int i = 0; i < 9; i++) CHECK(fabs(h.h[i] - h2.h[i]) < 1e-9);
    const double flat[4][2] = { { 1, 1 }, { 1, 1 }, { 1, 1 }, { 1, 1 } };
    CHECK(homography_fit(&h, flat) == -1 && !h.valid);
}

static void test_mapping(void)
{
    gm_config_t c;
    config_defaults(&c);
    engine_t e;
    engine_init(&e, &c);

    step(&e, 0, 512, 384, 1, 0.0);
    CHECK(e.mouse.on_screen && fabs(e.mouse.x - 0.5) < 1e-9 && e.mouse.buttons == 0);
    CHECK(e.pad.left_x == 128 && e.pad.left_y == 128);

    step(&e, WM_B, 512, 384, 1, 0.01);
    CHECK(e.mouse.buttons == GM_MOUSE_LEFT && (e.pad.buttons & PAD_BUTTON_R2) && e.pad.r2 == 255);

    step(&e, WM_B, 0, 0, 0, 0.02); /* shoot off screen = reload */
    CHECK(!e.mouse.on_screen && e.mouse.buttons == GM_MOUSE_RIGHT && e.pad.r2 == 0 && e.pad.l2 == 255);

    CHECK(step(&e, WM_HOME | WM_TWO, 512, 384, 1, 0.03) == GM_EVENT_PROFILE);
    CHECK(e.cfg.active == GM_PROFILE_MEDIA && e.pad.buttons == 0);
    step(&e, WM_A, 512, 384, 1, 0.04);
    CHECK(e.pad.buttons == PAD_BUTTON_CROSS);
}

static void test_combos(void)
{
    gm_config_t c;
    config_defaults(&c);
    engine_t e;
    engine_init(&e, &c);

    CHECK(step(&e, WM_PLUS | WM_MINUS, 512, 384, 1, 0.0) == GM_EVENT_NONE);
    CHECK(e.pad.buttons == 0);
    CHECK(step(&e, WM_PLUS | WM_MINUS, 512, 384, 1, 2.1) == GM_EVENT_CAL_START);
    CHECK(step(&e, WM_PLUS | WM_MINUS, 512, 384, 1, 2.2) == GM_EVENT_NONE);

    const int corners[4][2] = { { 800, 200 }, { 250, 230 }, { 280, 560 }, { 780, 590 } };
    double t = 3.0;
    int ev = GM_EVENT_NONE;
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 200; k++, t += 0.01) step(&e, 0, corners[i][0], corners[i][1], 1, t);
        ev = step(&e, WM_B, corners[i][0], corners[i][1], 1, t += 0.01);
        CHECK(e.mouse.buttons == 0);
    }
    CHECK(ev == GM_EVENT_CAL_VERIFY && e.cal.valid && !e.calibrating && e.verifying);
    /* Aiming at the first target lands on it, inset from the picture's corner. */
    for (int k = 0; k < 300; k++, t += 0.01) step(&e, 0, corners[0][0], corners[0][1], 1, t);
    const double *q = e.target;
    CHECK(q[0] >= CAL_INSET - 1e-9 && q[1] > 0.25 && q[3] < 0.82 && q[0] < q[2] && q[1] < q[3]);
    CHECK((fabs(e.mouse.x - q[0]) < 0.01 || fabs(e.mouse.x - q[2]) < 0.01) &&
          (fabs(e.mouse.y - q[1]) < 0.01 || fabs(e.mouse.y - q[3]) < 0.01));
    CHECK(step(&e, WM_B, corners[0][0], corners[0][1], 1, t += 0.01) == GM_EVENT_CAL_SHOT);
    CHECK(e.shots == 1 && e.pad.buttons == 0);
    step(&e, 0, 512, 384, 1, t += 0.01);
    CHECK(step(&e, WM_PLUS, 512, 384, 1, t += 0.01) == GM_EVENT_CAL_DONE && !e.verifying);
    step(&e, 0, 512, 384, 1, t += 0.01);

    /* Home + A plugs the controller in and out, and A does not reach the game. */
    CHECK(step(&e, WM_HOME, 512, 384, 1, t += 0.01) == GM_EVENT_NONE);
    CHECK(step(&e, WM_HOME | WM_A, 512, 384, 1, t += 0.01) == GM_EVENT_PAD_TOGGLE && e.pad_on);
    step(&e, WM_A, 512, 384, 1, t += 0.01);
    CHECK(e.pad.buttons == 0);
    step(&e, 0, 512, 384, 1, t += 0.01);
    step(&e, WM_A, 512, 384, 1, t += 0.01);
    CHECK(e.pad.buttons == PAD_BUTTON_L2);
    step(&e, 0, 512, 384, 1, t += 0.01);
    step(&e, WM_HOME, 512, 384, 1, t += 0.01);
    CHECK(step(&e, WM_HOME | WM_A, 512, 384, 1, t += 0.01) == GM_EVENT_PAD_TOGGLE && !e.pad_on);

    const uint16_t quit = WM_HOME | WM_PLUS | WM_MINUS;
    CHECK(step(&e, quit, 512, 384, 1, t += 1) == GM_EVENT_NONE);
    CHECK(step(&e, quit, 512, 384, 1, t += 2.1) == GM_EVENT_QUIT);
}

static void test_config(void)
{
    gm_config_t c;
    config_defaults(&c);
    char section[32] = "options";
    CHECK(config_line(&c, section, "profile = media  # comment") == 0 && c.active == GM_PROFILE_MEDIA);
    CHECK(config_line(&c, section, "vpad=0") == 0 && !c.vpad);
    CHECK(c.idle_minutes == 5 && config_line(&c, section, "idle_minutes = 0") == 0 && c.idle_minutes == 0);
    CHECK(config_line(&c, section, "picture = 16:9") == 0 && c.picture > 1.7);
    CHECK(config_line(&c, section, "picture = wide") == -1);
    CHECK(config_line(&c, section, "window = 0, 0, 1920, 1080") == 0 && c.window[2] == 1920);
    CHECK(config_line(&c, section, "window = 1,2,3") == -1);
    CHECK(config_line(&c, section, "[gun.pad]") == 0);
    CHECK(config_line(&c, section, "B = cross") == 0 && c.profile[0].pad[1] == PAD_BUTTON_CROSS);
    CHECK(config_line(&c, section, "stick=right") == 0 && c.profile[0].stick == GM_STICK_RIGHT);
    CHECK(config_line(&c, section, "B = banana") == -1);
    CHECK(config_line(&c, section, "[media.mouse]") == 0);
    CHECK(config_line(&c, section, "two = left") == 0 && c.profile[1].mouse[3] == GM_MOUSE_LEFT);
}

int main(void)
{
    test_parse();
    test_bar();
    test_homography();
    test_mapping();
    test_combos();
    test_config();
    printf("%s (%d failure(s))\n", failures ? "FAILED" : "OK", failures);
    return failures != 0;
}
