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

#include <math.h>

#include <SDL3/SDL.h>

#include "video.h"
#include "video3d.h"
#include "mesh.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define RADIUS 8.0f
#define GROUND (-RADIUS)             /* bottom of the sheet, before lifting */

/* The corner that tears is on the right, towards the viewer. Angles are around
 * the ghost, from the right. */
#define TEARTOP   (-0.45f)           /* angle where the tear is highest */
#define TEARFRONT (-1.65f)
#define TEARBACK  (0.70f)
#define TEARHEIGHT 7.0f

enum {X, Y, Z};

static int torn_skirt, leg, stitches;
static int pupils_ahead, pupils_up, pupils_tear;
static int nail, scraps[4];
static int bare_body[2], bare_eyes, bare_pupils;
static int dragged[2];


/* how high the sheet is torn at an angle */
static float tear(float angle) {
    float t;

    if (angle < TEARFRONT || angle > TEARBACK) return 0.0f;
    if (angle < TEARTOP) t = (angle - TEARFRONT) / (TEARTOP - TEARFRONT);
    else                 t = (TEARBACK - angle) / (TEARBACK - TEARTOP);
    return TEARHEIGHT * t;
}


/* the tear has a ragged edge */
static void place_torn_skirt(float u, float v, float *p) {
    float angle = 2.0f * M_PI * u - M_PI;
    float wave = -0.1f * RADIUS * cosf(8.0f * angle);
    float up = tear(angle);
    float bottom;

    if (up > 0.0f) wave = 0.45f * asinf(sinf(22.0f * angle));
    bottom = GROUND + up + wave;

    p[X] = RADIUS * cosf(angle);
    p[Y] = RADIUS * sinf(angle);
    p[Z] = bottom * (1.0f - v);
}


/* a smooth line through evenly spaced heights, t is from 0 to count-1 */
static float smooth(const float *at, int count, float t) {
    int i = SDL_clamp((int)t, 0, count - 2);
    float f = t - i;
    float b = at[i], c = at[i+1];
    float a = i > 0 ? at[i-1] : 2.0f * b - c;
    float d = i < count - 2 ? at[i+2] : 2.0f * c - b;

    return b + 0.5f * f * (c - a + f * (2.0f*a - 5.0f*b + 4.0f*c - d
                                        + f * (3.0f * (b - c) + d - a)));
}


/* A bare leg shows through the tear. It bulges at the calf, and the foot points
 * out of the hole. */
#define LEGX  5.4f
#define LEGY  (-2.6f)
#define TOES  (-0.10f)       /* angle */

static void place_leg(float u, float v, float *p) {
    static const float size[] = {1.1f, 1.05f, 1.5f, 1.85f, 1.6f, 1.6f, 1.6f};
    float angle = 2.0f * M_PI * u;
    float r = smooth(size, 7, v * 6.0f);

    p[X] = LEGX + r * cosf(angle);
    p[Y] = LEGY + r * sinf(angle);
    p[Z] = GROUND + 1.0f + 7.5f * v;
}


/* a foot under an ankle, pointing towards an angle */
static float foot_x, foot_y, foot_toes, foot_size;

static void place_foot(float u, float v, float *p) {
    float angle = 2.0f * M_PI * u;
    float up = 0.5f * M_PI * v;
    float ahead = 1.0f + 2.7f * cosf(up) * cosf(angle);
    float across = (1.35f + 0.12f * ahead) * cosf(up) * sinf(angle);

    p[X] = foot_x + foot_size * (ahead * cosf(foot_toes) - across * sinf(foot_toes));
    p[Y] = foot_y + foot_size * (ahead * sinf(foot_toes) + across * cosf(foot_toes));
    p[Z] = GROUND + 0.1f + foot_size * 1.9f * sinf(up);
}

static void make_foot(float x, float y, float toes, float size) {
    foot_x = x;
    foot_y = y;
    foot_toes = toes;
    foot_size = size;
    mesh_surface(place_foot, 48, 12);
}


/* a stitch along the surface of the sheet, with round ends */
#define THREAD 0.6f

static float thread_from[2], thread_to[2];       /* angle and height */

static void place_thread(float u, float v, float *p) {
    float along = (thread_to[0] - thread_from[0]) * RADIUS;
    float up = thread_to[1] - thread_from[1];
    float length = sqrtf(along * along + up * up);
    float turn = 2.0f * M_PI * u;
    float end = 2.0f * v - 1.0f;                 /* -1 to 1 */
    float thick = THREAD * sqrtf(SDL_max(1.0f - powf(end, 6.0f), 0.0f));
    float side = thick * cosf(turn) / length;
    float r = RADIUS + thick * sinf(turn);
    float a = thread_from[0] + (thread_to[0] - thread_from[0]) * v - side * up / RADIUS;

    p[X] = r * cosf(a);
    p[Y] = r * sinf(a);
    p[Z] = thread_from[1] + up * v + side * along;
}


/* the mended tear, sewn up with separate stitches */
static void make_stitches(void) {
    const float low = GROUND + 1.2f;
    const float top = GROUND + TEARHEIGHT;
    int side, i;

    stitches = mesh_new();
    for (side = 0; side < 2; side++) {
        float end = side ? TEARBACK : TEARFRONT;
        const int count = 3;

        for (i = 0; i < count; i++) {
            /* gaps are much shorter than stitches */
            float from = (i + 0.14f) / count;
            float to = (i + 0.86f) / count;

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
static float scrap_length, scrap_width, scrap_height, scrap_ragged;

static void place_scrap(float u, float v, float *p) {
    float angle = M_PI * u;
    float open = powf(v, 0.8f);                  /* 0 at the nail */
    float w = 0.5f + (scrap_width - 0.5f) * open;
    float h = 2.6f + (scrap_height - 2.6f) * open;
    float fold = 1.0f + 0.10f * sinf(7.0f * angle) * open;
    float rag = scrap_ragged * open * asinf(sinf(9.0f * angle));

    p[X] = 0.6f - (scrap_length + 0.6f + rag) * v;
    p[Y] = w * cosf(angle) * fold;
    p[Z] = GROUND + 0.3f + h * sinf(angle) * fold;
}

static int make_scrap(float length, float width, float height, float ragged) {
    int model = mesh_new();

    scrap_length = length;
    scrap_width = width;
    scrap_height = height;
    scrap_ragged = ragged;
    mesh_surface(place_scrap, 64, 16);
    return model;
}


static void place_nail(float u, float v, float *p) {
    /* outline from the ground up to the middle of its flat head */
    static const float r[] = {0.45f, 0.45f, 1.1f, 1.1f, 0.0f};
    static const float z[] = {0.0f, 3.6f, 3.6f, 4.2f, 4.2f};
    float t = v * 4.0f;
    int i = SDL_min((int)t, 3);
    float angle = 2.0f * M_PI * u;
    float radius = r[i] + (r[i+1] - r[i]) * (t - i);

    p[X] = radius * cosf(angle);
    p[Y] = radius * sinf(angle);
    p[Z] = GROUND + z[i] + (z[i+1] - z[i]) * (t - i);
}


/* The ghost without its sheet, a small body on two legs that leans forwards as
 * it walks */
static void place_bare_body(float u, float v, float *p) {
    float angle = 2.0f * M_PI * u;
    float up = M_PI * (v - 0.5f);
    float r = (3.8f - 0.5f * sinf(up)) * cosf(up);        /* wider at the hips */
    float height = 6.4f + 4.0f * sinf(up);

    p[X] = 0.42f * (height - 6.4f) + r * cosf(angle);
    p[Y] = r * sinf(angle);
    p[Z] = GROUND + height;
}


/* from the ankle to the hip */
static float ankle_x, hip_x, bare_leg_y;

static void place_bare_leg(float u, float v, float *p) {
    static const float size[] = {0.9f, 0.9f, 1.3f, 1.8f, 2.1f};
    float angle = 2.0f * M_PI * u;
    float r = smooth(size, 5, v * 4.0f);

    p[X] = ankle_x + (hip_x - ankle_x) * v + r * cosf(angle);
    p[Y] = bare_leg_y + r * sinf(angle);
    p[Z] = GROUND + 0.8f + 4.2f * v;
}

static void make_bare_leg(float ankle, float hip, float y) {
    ankle_x = ankle;
    hip_x = hip;
    bare_leg_y = y;
    mesh_surface(place_bare_leg, 32, 16);
    make_foot(ankle, y, 0.0f, 0.75f);
}


#define BAREEYE 2.0f
#define BAREX   4.3f

static float bare_side;

static void place_bare_pupil(float u, float v, float *p) {
    float angle = 2.0f * M_PI * u;
    float a = 0.62f * v;

    p[X] = BAREX + BAREEYE * 1.04f * cosf(a);
    p[Y] = bare_side + BAREEYE * 1.04f * sinf(a) * cosf(angle);
    p[Z] = GROUND + 9.0f + BAREEYE * 1.04f * sinf(a) * sinf(angle);
}


/* The sheet in a heap, pulled along the ground. It stops at the back foot, so as
 * not to hide it. */
static int drag_step;

static void place_dragged(float u, float v, float *p) {
    float angle = 2.0f * M_PI * u;
    float edge = 1.0f + 0.10f * sinf(7.0f * angle + drag_step * 2.0f)
                      + 0.05f * sinf(11.0f * angle);
    float x = 5.2f * v * edge * cosf(angle);
    float y = 4.2f * v * edge * sinf(angle);
    float crease = 0.35f * sinf(1.7f * x + 0.8f * y + drag_step * 2.2f) * v;
    float hill = drag_step ? 1.8f + 1.0f * cosf(1.0f * (x + 1.5f))
                           : 2.1f + 1.0f * cosf(0.7f * (x + 0.5f));

    p[X] = x - 2.6f;
    p[Y] = y;
    p[Z] = GROUND + 0.1f + (hill + crease) * (1.0f - powf(v, 4.0f));
}


void construct_torn_ghost(void) {
    int i;

    torn_skirt = mesh_new();
    mesh_surface(place_torn_skirt, 512, 1);
    leg = mesh_new();
    mesh_surface(place_leg, 32, 32);
    make_foot(LEGX, LEGY, TOES, 1.0f);
    make_stitches();

    pupils_ahead = new_pupils(0.0f, 0.0f);
    pupils_up = new_pupils(0.0f, 0.95f);
    pupils_tear = new_pupils(0.75f, 0.0f);

    nail = mesh_new();
    mesh_surface(place_nail, 24, 4);
    /* These reach inside the ghost, which moves a little during each */
    scraps[0] = make_scrap(11.0f, 4.0f, 6.5f, 0.0f);
    scraps[1] = make_scrap(14.0f, 4.0f, 6.0f, 0.0f);
    scraps[2] = make_scrap(17.0f, 3.6f, 5.0f, 0.0f);
    scraps[3] = make_scrap(5.5f, 2.0f, 2.2f, 0.5f);       /* left behind */

    for (i = 0; i < 2; i++) {
        /* each step of the original is about this long */
        bare_body[i] = mesh_new();
        mesh_surface(place_bare_body, 64, 32);
        make_bare_leg(i ? -4.3f : -5.3f, -1.4f, -1.6f);
        make_bare_leg(i ?  4.6f :  2.7f,  0.6f,  1.6f);
        drag_step = i;
        dragged[i] = mesh_new();
        mesh_surface(place_dragged, 96, 24);
    }
    bare_eyes = mesh_new();
    mesh_sphere(BAREX,  2.1f, GROUND + 9.0f, BAREEYE, 32, 32);
    mesh_sphere(BAREX, -2.1f, GROUND + 9.0f, BAREEYE, 32, 32);
    bare_pupils = mesh_new();
    bare_side = 2.1f;
    mesh_surface(place_bare_pupil, 24, 6);
    bare_side = -2.1f;
    mesh_surface(place_bare_pupil, 24, 6);
}


/* looking up at first, then round at the tear */
void draw_torn_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0f, 0.0f, GHOST_LIFT);

    COLORGL(3);
    mesh_draw(ghost_head_model);
    mesh_draw(torn_skirt);
    COLORGL(2);
    mesh_draw(leg);

    matrix_rotate(90.0f, 0.0f, 0.0f, -1.0f);
    draw_eyes(sprite == 50 ? pupils_up : pupils_tear, color, 0);
    matrix_pop();
}


void draw_patched_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0f, 0.0f, GHOST_LIFT);

    COLORGL(3);
    mesh_draw(ghost_head_model);
    COLORGL(1);
    mesh_draw(stitches);

    matrix_push();
    matrix_rotate(180.0f, 0.0f, 0.0f, -1.0f);
    draw_eyes(pupils_ahead, color, 2);
    matrix_pop();

    COLORGL(3);
    if (sprite & 0x01) matrix_rotate(360.0f / 16.0f, 0.0f, 0.0f, 1.0f);
    mesh_draw(ghost_skirt_model);
    matrix_pop();
}


void draw_bare_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0f, 0.0f, GHOST_LIFT);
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
    matrix_translate(0.0f, 0.0f, GHOST_LIFT);
    COLORGL(3);
    mesh_draw(dragged[sprite & 0x01]);
    matrix_pop();
}


/* All of the nail and cloth is drawn with the top right one of its tiles */
void draw_nail(int tile, int color) {
    if (tile > 96 && (tile & 1)) return;                 /* bottom */
    if (tile == 102 || tile == 106) return;              /* left */

    matrix_push();
    matrix_translate(3.5f, 0.0f, GHOST_LIFT);
    COLORGL(1);
    mesh_draw(nail);
    if (tile >= 98) {
        COLORGL(3);
        mesh_draw(scraps[tile < 100 ? 0 : tile < 104 ? 1 : tile < 108 ? 2 : 3]);
    }
    matrix_pop();
}
