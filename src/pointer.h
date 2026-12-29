/* Pointer math: sensor bar midpoint, One Euro filter, 4-corner homography. */
#ifndef GM_POINTER_H
#define GM_POINTER_H

#include "wiimote.h"

typedef struct {
    double min_cutoff, beta, d_cutoff;
    double x_prev, dx_prev, t_prev;
    int primed;
} one_euro_t;

typedef struct {
    double h[9];
    int valid;
} homography_t;

/* Resets a filter with the given tuning. */
void euro_init(one_euro_t *f, double min_cutoff, double beta);

/* Filters one sample taken at time t (seconds). */
double euro_filter(one_euro_t *f, double x, double t);

/* The last accepted pair, used to tell the sensor bar from stray lights. */
typedef struct {
    int primed;
    double x, y, sep, angle;
} bar_t;

/*
 * Picks the pair of points that is the bar and returns its midpoint with wrist
 * roll removed; returns -1 with fewer than two points.
 */
int pointer_bar(bar_t *bar, const wm_point_t ir[4], double *x, double *y);

/* Fits H so that four camera samples, in any order, map to the screen corners. */
int homography_fit(homography_t *out, const double samples[4][2]);

/* Maps a camera position to screen coordinates, 0..1 when on screen. */
void pointer_map(const homography_t *h, double x, double y, double *u, double *v);

#endif
