/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * torn.c
 *
 * OpenGL 3D models of the ghost that tears its sheet on a nail, as seen in the
 * second and third cutscenes
 *
 * These are only ever seen from one side in the original, facing the way they
 * go. x is to the right, y away from the viewer and z up.
 */

#include <SDL3/SDL.h>
#include <math.h>

#include "mesh.h"
#include "video.h"
#include "video3d.h"

#define GROUND (-RADIUS) /* bottom of the sheet, before lifting */

/* The corner that tears is on the right, towards the viewer. Angles are around
 * the ghost, from the right. */
#define TEARTOP (-0.45) /* angle where the tear is highest */
#define TEARFRONT (-1.65)
#define TEARBACK (0.70)
#define TEARHEIGHT 7.0

static int torn_skirt, leg, stitches;
static int pupils_ahead, pupils_up, pupils_tear;
static int nail, scraps[4];
static int bare_body[2], bare_eyes, bare_pupils;
static int dragged[2];

/* how high the sheet is torn at an angle */
static double tear(double angle) {
    double t;

    if (angle < TEARFRONT || angle > TEARBACK) return 0.0;
    if (angle < TEARTOP)
        t = (angle - TEARFRONT) / (TEARTOP - TEARFRONT);
    else
        t = (TEARBACK - angle) / (TEARBACK - TEARTOP);
    return TEARHEIGHT * t;
}

/* the tear has a ragged edge */
static void place_torn_skirt(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u - SDL_PI_D;
    double wave = -0.1 * RADIUS * cos(8.0 * angle);
    double up = tear(angle);
    double bottom;

    if (up > 0.0) wave = 0.45 * asin(sin(22.0 * angle));
    bottom = GROUND + up + wave;

    p[X] = RADIUS * cos(angle);
    p[Y] = RADIUS * sin(angle);
    p[Z] = bottom * (1.0 - v);
}

/* a smooth line through evenly spaced heights, t is from 0 to count-1 */
static double smooth(const double *at, int count, double t) {
    int i = SDL_clamp((int)t, 0, count - 2);
    double f = t - i;
    double b = at[i], c = at[i + 1];
    double a = i > 0 ? at[i - 1] : 2.0 * b - c;
    double d = i < count - 2 ? at[i + 2] : 2.0 * c - b;

    return b +
           0.5 * f * (c - a + f * (2.0 * a - 5.0 * b + 4.0 * c - d + f * (3.0 * (b - c) + d - a)));
}

/* A bare leg shows through the tear. It bulges at the calf, and the foot points
 * out of the hole. */
#define LEGX 5.4
#define LEGY (-2.6)
#define TOES (-0.10) /* angle */

static void place_leg(double u, double v, double *p) {
    static const double size[] = {1.1, 1.05, 1.5, 1.85, 1.6, 1.6, 1.6};
    double angle = 2.0 * SDL_PI_D * u;
    double r = smooth(size, 7, v * 6.0);

    p[X] = LEGX + r * cos(angle);
    p[Y] = LEGY + r * sin(angle);
    p[Z] = GROUND + 1.0 + 7.5 * v;
}

/* a foot under an ankle, pointing towards an angle */
static double foot_x, foot_y, foot_toes, foot_size;

static void place_foot(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double up = 0.5 * SDL_PI_D * v;
    double ahead = 1.0 + 2.7 * cos(up) * cos(angle);
    double across = (1.35 + 0.12 * ahead) * cos(up) * sin(angle);

    p[X] = foot_x + foot_size * (ahead * cos(foot_toes) - across * sin(foot_toes));
    p[Y] = foot_y + foot_size * (ahead * sin(foot_toes) + across * cos(foot_toes));
    p[Z] = GROUND + 0.1 + foot_size * 1.9 * sin(up);
}

static void make_foot(double x, double y, double toes, double size) {
    foot_x = x;
    foot_y = y;
    foot_toes = toes;
    foot_size = size;
    mesh_surface(place_foot, 48, 12);
}

/* a stitch along the surface of the sheet, with round ends */
#define THREAD 0.6

static double thread_from[2], thread_to[2]; /* angle and height */

static void place_thread(double u, double v, double *p) {
    double along = (thread_to[0] - thread_from[0]) * RADIUS;
    double up = thread_to[1] - thread_from[1];
    double length = sqrt(along * along + up * up);
    double turn = 2.0 * SDL_PI_D * u;
    double end = 2.0 * v - 1.0; /* -1 to 1 */
    double thick = THREAD * sqrt(SDL_max(1.0 - pow(end, 6.0), 0.0));
    double side = thick * cos(turn) / length;
    double r = RADIUS + thick * sin(turn);
    double a = thread_from[0] + (thread_to[0] - thread_from[0]) * v - side * up / RADIUS;

    p[X] = r * cos(a);
    p[Y] = r * sin(a);
    p[Z] = thread_from[1] + up * v + side * along;
}

/* the mended tear, sewn up with separate stitches */
static void make_stitches(void) {
    const double low = GROUND + 1.2;
    const double top = GROUND + TEARHEIGHT;
    int side, i;

    stitches = mesh_new();
    for (side = 0; side < 2; side++) {
        double end = side ? TEARBACK : TEARFRONT;
        const int count = 3;

        for (i = 0; i < count; i++) {
            /* gaps are much shorter than stitches */
            double from = (i + 0.14) / count;
            double to = (i + 0.86) / count;

            thread_from[0] = TEARTOP + (end - TEARTOP) * from;
            thread_from[1] = top + (low - top) * from;
            thread_to[0] = TEARTOP + (end - TEARTOP) * to;
            thread_to[1] = top + (low - top) * to;
            mesh_surface(place_thread, 12, 16);
        }
    }
}

/* The cloth caught on the nail is like the end of a tent, with the nail at the
 * point. The middle of the nail is at 0. */
static double scrap_length, scrap_width, scrap_height, scrap_ragged;

static void place_scrap(double u, double v, double *p) {
    double angle = SDL_PI_D * u;
    double open = pow(v, 0.8); /* 0 at the nail */
    double w = 0.5 + (scrap_width - 0.5) * open;
    double h = 2.6 + (scrap_height - 2.6) * open;
    double fold = 1.0 + 0.10 * sin(7.0 * angle) * open;
    double rag = scrap_ragged * open * asin(sin(9.0 * angle));

    p[X] = 0.6 - (scrap_length + 0.6 + rag) * v;
    p[Y] = w * cos(angle) * fold;
    p[Z] = GROUND + 0.3 + h * sin(angle) * fold;
}

static int make_scrap(double length, double width, double height, double ragged) {
    int model = mesh_new();

    scrap_length = length;
    scrap_width = width;
    scrap_height = height;
    scrap_ragged = ragged;
    mesh_surface(place_scrap, 64, 16);
    return model;
}

static void place_nail(double u, double v, double *p) {
    /* outline from the ground up to the middle of its flat head */
    static const double r[] = {0.45, 0.45, 1.1, 1.1, 0.0};
    static const double z[] = {0.0, 3.6, 3.6, 4.2, 4.2};
    double t = v * 4.0;
    int i = SDL_min((int)t, 3);
    double angle = 2.0 * SDL_PI_D * u;
    double radius = r[i] + (r[i + 1] - r[i]) * (t - i);

    p[X] = radius * cos(angle);
    p[Y] = radius * sin(angle);
    p[Z] = GROUND + z[i] + (z[i + 1] - z[i]) * (t - i);
}

/* The ghost without its sheet, a small body on two legs that leans forwards as
 * it walks */
static void place_bare_body(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double up = SDL_PI_D * (v - 0.5);
    double r = (3.8 - 0.5 * sin(up)) * cos(up); /* wider at the hips */
    double height = 6.4 + 4.0 * sin(up);

    p[X] = 0.42 * (height - 6.4) + r * cos(angle);
    p[Y] = r * sin(angle);
    p[Z] = GROUND + height;
}

/* from the ankle to the hip */
static double ankle_x, hip_x, bare_leg_y;

static void place_bare_leg(double u, double v, double *p) {
    static const double size[] = {0.9, 0.9, 1.3, 1.8, 2.1};
    double angle = 2.0 * SDL_PI_D * u;
    double r = smooth(size, 5, v * 4.0);

    p[X] = ankle_x + (hip_x - ankle_x) * v + r * cos(angle);
    p[Y] = bare_leg_y + r * sin(angle);
    p[Z] = GROUND + 0.8 + 4.2 * v;
}

static void make_bare_leg(double ankle, double hip, double y) {
    ankle_x = ankle;
    hip_x = hip;
    bare_leg_y = y;
    mesh_surface(place_bare_leg, 32, 16);
    make_foot(ankle, y, 0.0, 0.75);
}

#define BAREEYE 2.0
#define BAREX 4.3

static double bare_side;

static void place_bare_pupil(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double a = 0.62 * v;

    p[X] = BAREX + BAREEYE * 1.04 * cos(a);
    p[Y] = bare_side + BAREEYE * 1.04 * sin(a) * cos(angle);
    p[Z] = GROUND + 9.0 + BAREEYE * 1.04 * sin(a) * sin(angle);
}

/* The sheet in a heap, pulled along the ground. It stops at the back foot, so as
 * not to hide it. */
static int drag_step;

static void place_dragged(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double edge = 1.0 + 0.10 * sin(7.0 * angle + drag_step * 2.0) + 0.05 * sin(11.0 * angle);
    double x = 5.2 * v * edge * cos(angle);
    double y = 4.2 * v * edge * sin(angle);
    double crease = 0.35 * sin(1.7 * x + 0.8 * y + drag_step * 2.2) * v;
    double hill = drag_step ? 1.8 + 1.0 * cos(1.0 * (x + 1.5)) : 2.1 + 1.0 * cos(0.7 * (x + 0.5));

    p[X] = x - 2.6;
    p[Y] = y;
    p[Z] = GROUND + 0.1 + (hill + crease) * (1.0 - pow(v, 4.0));
}

void construct_torn_ghost(void) {
    int i;

    torn_skirt = mesh_new();
    mesh_surface(place_torn_skirt, 512, 1);
    leg = mesh_new();
    mesh_surface(place_leg, 32, 32);
    make_foot(LEGX, LEGY, TOES, 1.0);
    make_stitches();

    pupils_ahead = new_pupils(0.0, 0.0);
    pupils_up = new_pupils(0.0, 0.95);
    pupils_tear = new_pupils(0.75, 0.0);

    nail = mesh_new();
    mesh_surface(place_nail, 24, 4);
    /* These reach inside the ghost, which moves a little during each */
    scraps[0] = make_scrap(11.0, 4.0, 6.5, 0.0);
    scraps[1] = make_scrap(14.0, 4.0, 6.0, 0.0);
    scraps[2] = make_scrap(17.0, 3.6, 5.0, 0.0);
    scraps[3] = make_scrap(5.5, 2.0, 2.2, 0.5); /* left behind */

    for (i = 0; i < 2; i++) {
        /* each step of the original is about this long */
        bare_body[i] = mesh_new();
        mesh_surface(place_bare_body, 64, 32);
        make_bare_leg(i ? -4.3 : -5.3, -1.4, -1.6);
        make_bare_leg(i ? 4.6 : 2.7, 0.6, 1.6);
        drag_step = i;
        dragged[i] = mesh_new();
        mesh_surface(place_dragged, 96, 24);
    }
    bare_eyes = mesh_new();
    mesh_sphere(BAREX, 2.1, GROUND + 9.0, BAREEYE, 32, 32);
    mesh_sphere(BAREX, -2.1, GROUND + 9.0, BAREEYE, 32, 32);
    bare_pupils = mesh_new();
    bare_side = 2.1;
    mesh_surface(place_bare_pupil, 24, 6);
    bare_side = -2.1;
    mesh_surface(place_bare_pupil, 24, 6);
}

/* looking up at first, then round at the tear */
void draw_torn_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0, 0.0, GHOST_LIFT);

    COLORGL(3);
    mesh_draw(ghost_head_model);
    mesh_draw(torn_skirt);
    COLORGL(2);
    mesh_draw(leg);

    matrix_rotate(90.0, 0.0, 0.0, -1.0);
    draw_eyes(sprite == 50 ? pupils_up : pupils_tear, color, 0);
    matrix_pop();
}

void draw_patched_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0, 0.0, GHOST_LIFT);

    COLORGL(3);
    mesh_draw(ghost_head_model);
    COLORGL(1);
    mesh_draw(stitches);

    matrix_push();
    matrix_rotate(180.0, 0.0, 0.0, -1.0);
    draw_eyes(pupils_ahead, color, 2);
    matrix_pop();

    COLORGL(3);
    if (sprite & 0x01) matrix_rotate(360.0 / 16.0, 0.0, 0.0, 1.0);
    mesh_draw(ghost_skirt_model);
    matrix_pop();
}

void draw_bare_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0, 0.0, GHOST_LIFT);
    COLORGL(3);
    mesh_draw(bare_body[sprite & 0x01]);
    COLORGL(1);
    mesh_draw(bare_eyes);
    COLORGL(2);
    mesh_draw(bare_pupils);
    matrix_pop();
}

void draw_dragged_sheet(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0, 0.0, GHOST_LIFT);
    COLORGL(3);
    mesh_draw(dragged[sprite & 0x01]);
    matrix_pop();
}

/* All of the nail and cloth is drawn with the top right one of its tiles */
void draw_nail(int tile, int color) {
    if (tile > 96 && (tile & 1)) return;    /* bottom */
    if (tile == 102 || tile == 106) return; /* left */

    matrix_push();
    matrix_translate(3.5, 0.0, GHOST_LIFT);
    COLORGL(1);
    mesh_draw(nail);
    if (tile >= 98) {
        COLORGL(3);
        mesh_draw(scraps[tile < 100 ? 0 : tile < 104 ? 1 : tile < 108 ? 2 : 3]);
    }
    matrix_pop();
}
