/* Pointer math, ported from pointer.py and calibration.py in this repo. */
#include "pointer.h"

#include <math.h>
#include <string.h>

#define CAMERA_W 1024.0
#define CAMERA_H 768.0

void euro_init(one_euro_t *f, double min_cutoff, double beta)
{
    memset(f, 0, sizeof(*f));
    f->min_cutoff = min_cutoff;
    f->beta = beta;
    f->d_cutoff = 1.0;
}

static double alpha(double cutoff, double dt)
{
    double tau = 1.0 / (2.0 * 3.14159265358979323846 * cutoff);
    return 1.0 / (1.0 + tau / dt);
}

double euro_filter(one_euro_t *f, double x, double t)
{
    if (!f->primed) {
        f->primed = 1;
        f->t_prev = t;
        f->x_prev = x;
        f->dx_prev = 0.0;
        return x;
    }
    double dt = t - f->t_prev;
    if (dt < 1e-6) dt = 1e-6;
    f->t_prev = t;

    double a = alpha(f->d_cutoff, dt);
    f->dx_prev = a * ((x - f->x_prev) / dt) + (1.0 - a) * f->dx_prev;

    a = alpha(f->min_cutoff + f->beta * fabs(f->dx_prev), dt);
    f->x_prev = a * x + (1.0 - a) * f->x_prev;
    return f->x_prev;
}

#define MIN_SEPARATION 40.0

int pointer_bar(bar_t *bar, const wm_point_t ir[4], double *x, double *y)
{
    double best = 0, mx = 0, my = 0, sep = 0, angle = 0;
    int found = 0;
    for (int i = 0; i < 4; i++) {
        for (int j = i + 1; j < 4; j++) {
            if (!ir[i].visible || !ir[j].visible) continue;
            /* left point first, so the angle is the roll, within +/-90 degrees */
            const wm_point_t *l = ir[i].x <= ir[j].x ? &ir[i] : &ir[j];
            const wm_point_t *r = l == &ir[i] ? &ir[j] : &ir[i];
            double dx = r->x - l->x, dy = r->y - l->y;
            double d = sqrt(dx * dx + dy * dy), a = atan2(dy, dx);
            if (d < MIN_SEPARATION) continue;
            double cx = (l->x + r->x) / 2.0, cy = (l->y + r->y) / 2.0;
            /* like the last pair if there was one, else the most level */
            double cost = bar->primed
                              ? fabs(d - bar->sep) + fabs(a - bar->angle) * 200.0 +
                                    hypot(cx - bar->x, cy - bar->y) / 4.0
                              : fabs(a) * 200.0 - d / 10.0;
            if (!found || cost < best) {
                found = 1;
                best = cost;
                mx = cx;
                my = cy;
                sep = d;
                angle = a;
            }
        }
    }
    if (!found) return -1;
    *bar = (bar_t){ 1, mx, my, sep, angle };

    double dx = mx - CAMERA_W / 2, dy = my - CAMERA_H / 2;
    double c = cos(-angle), sn = sin(-angle);
    *x = CAMERA_W / 2 + dx * c - dy * sn;
    *y = CAMERA_H / 2 + dx * sn + dy * c;
    return 0;
}

/* Puts four samples in TL, TR, BR, BL order; the camera sees the screen mirrored. */
static void order_corners(const double in[4][2], double out[4][2])
{
    int by_y[4] = { 0, 1, 2, 3 };
    for (int i = 0; i < 4; i++)
        for (int j = i + 1; j < 4; j++)
            if (in[by_y[j]][1] < in[by_y[i]][1]) {
                int t = by_y[i];
                by_y[i] = by_y[j];
                by_y[j] = t;
            }
    int top_swap = in[by_y[0]][0] < in[by_y[1]][0];
    int bottom_swap = in[by_y[2]][0] < in[by_y[3]][0];
    const int pick[4] = { by_y[top_swap], by_y[!top_swap], by_y[2 + !bottom_swap], by_y[2 + bottom_swap] };
    for (int i = 0; i < 4; i++) {
        out[i][0] = in[pick[i]][0];
        out[i][1] = in[pick[i]][1];
    }
}

int homography_fit(homography_t *out, const double samples[4][2])
{
    double src[4][2];
    order_corners(samples, src);
    static const double DST[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    double m[8][9];

    out->valid = 0;
    /* h9 is fixed to 1; camera units are scaled to 0..1 to keep the system stable. */
    for (int i = 0; i < 4; i++) {
        double x = src[i][0] / CAMERA_W, y = src[i][1] / CAMERA_H;
        double u = DST[i][0], v = DST[i][1];
        double r1[9] = { x, y, 1, 0, 0, 0, -u * x, -u * y, u };
        double r2[9] = { 0, 0, 0, x, y, 1, -v * x, -v * y, v };
        memcpy(m[2 * i], r1, sizeof(r1));
        memcpy(m[2 * i + 1], r2, sizeof(r2));
    }
    for (int c = 0; c < 8; c++) {
        int pivot = c;
        for (int r = c + 1; r < 8; r++)
            if (fabs(m[r][c]) > fabs(m[pivot][c])) pivot = r;
        if (fabs(m[pivot][c]) < 1e-6) return -1; /* corners coincide or are in line */
        for (int k = 0; k < 9; k++) {
            double tmp = m[c][k];
            m[c][k] = m[pivot][k];
            m[pivot][k] = tmp;
        }
        for (int r = 0; r < 8; r++) {
            if (r == c) continue;
            double factor = m[r][c] / m[c][c];
            for (int k = c; k < 9; k++) m[r][k] -= factor * m[c][k];
        }
    }
    for (int i = 0; i < 8; i++) out->h[i] = m[i][8] / m[i][i];
    out->h[8] = 1.0;
    out->valid = 1;
    return 0;
}

void pointer_map(const homography_t *h, double x, double y, double *u, double *v)
{
    x /= CAMERA_W;
    y /= CAMERA_H;
    if (!h->valid) { /* uncalibrated: the camera sees the bar mirrored */
        *u = 1.0 - x;
        *v = y;
        return;
    }
    double w = h->h[6] * x + h->h[7] * y + h->h[8];
    if (fabs(w) < 1e-9) w = 1e-9;
    *u = (h->h[0] * x + h->h[1] * y + h->h[2]) / w;
    *v = (h->h[3] * x + h->h[4] * y + h->h[5]) / w;
}
