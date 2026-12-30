/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * ghost.c
 *
 * OpenGL 3D model of pacman ghost
 *
 * The ghost is 2.1 * RADIUS high
 *              2 * RADIUS wide
 */

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define SPRITE
#include "mesh.h"
#include "video.h"
#include "video3d.h"

#define RADIUS (8.0)
#define GHOST_EYE (2.0)

enum { X, Y, Z };
int ghost_head_model, ghost_skirt_model;
static int eyes_model, pupils_model, face_model;

static float head[SLICES][STACKS][3];
static float headnormals[SLICES][STACKS][3];
static float skirt[SLICES][3];

static float rotate[64];

extern Uint32 paldata[0x10];

/* Part of a slightly larger ball than the eye, facing forwards, then turned to
 * the ghost's left and tilted up. side is -1 or 1 */
static float pupil_side, pupil_turn, pupil_tilt;

static void place_pupil(float u, float v, float *p) {
    float beta = 2.0 * M_PI * u;
    float alpha = 0.62 * v; /* how much of the eye it covers */
    float x = GHOST_EYE * 1.04 * cos(alpha);
    float y = GHOST_EYE * 1.04 * sin(alpha) * cos(beta);
    float z = GHOST_EYE * 1.04 * sin(alpha) * sin(beta);

    float ahead = x * cos(pupil_tilt) - z * sin(pupil_tilt);

    p[X] = head[SLICES / 15][STACKS / 5][X] + ahead * cos(pupil_turn) - y * sin(pupil_turn);
    p[Y] = pupil_side * head[SLICES / 15][STACKS / 5][Y] + ahead * sin(pupil_turn) +
           y * cos(pupil_turn);
    p[Z] =
        head[SLICES / 15][STACKS / 5][Z] - RADIUS / 8.0 + x * sin(pupil_tilt) + z * cos(pupil_tilt);
}

static void make_pupil(int side, float turn, float tilt) {
    pupil_side = side;
    pupil_turn = turn;
    pupil_tilt = tilt;
    mesh_surface(place_pupil, 24, 6);
}

/* both pupils, looking to the ghost's left and up by these angles */
int new_pupils(float turn, float tilt) {
    int model = mesh_new();

    make_pupil(-1, turn, tilt);
    make_pupil(1, turn, tilt);
    return model;
}

/* a point just off the surface of the ghost, across is measured along it */
static void on_ghost(float across, float z, float off, float *p) {
    float r = (z > 0.0 ? sqrt(RADIUS * RADIUS - z * z) : RADIUS) + off;

    p[X] = r * cos(across / RADIUS);
    p[Y] = r * sin(across / RADIUS);
    p[Z] = z;
}

/* scared eyes are small and square */
static float scared_side;

static void place_scared_eye(float u, float v, float *p) {
    float c = cos(2.0 * M_PI * u), s = sin(2.0 * M_PI * u);
    float square = v / pow(pow(fabs(c), 5.0) + pow(fabs(s), 5.0), 0.2);

    on_ghost(scared_side * 2.3 + 1.15 * square * c, 1.1 + 1.25 * square * s,
             0.4 * (1.0 - pow(v, 6.0)), p);
}

/* and the mouth is a zigzag, down at both ends */
static void mouth_line(float t, float *across, float *z) {
    *across = 5.8 * (2.0 * t - 1.0);
    *z = -3.9 - 1.1 * asin(0.97 * cos(6.0 * M_PI * t)) / (0.5 * M_PI);
}

static void place_scared_mouth(float u, float v, float *p) {
    float a, z, a1, z1, a2, z2, length;
    float turn = 2.0 * M_PI * u;
    float thick = 0.55 * sqrt(1.0 - pow(2.0 * v - 1.0, 40.0)); /* close the ends */

    mouth_line(v, &a, &z);
    mouth_line(v - 0.004, &a1, &z1);
    mouth_line(v + 0.004, &a2, &z2);
    length = sqrt((a2 - a1) * (a2 - a1) + (z2 - z1) * (z2 - z1));
    on_ghost(a - thick * cos(turn) * (z2 - z1) / length, z + thick * cos(turn) * (a2 - a1) / length,
             thick * sin(turn), p);
}

static void make_face(void) {
    face_model = mesh_new();
    scared_side = -1.0;
    mesh_surface(place_scared_eye, 48, 8);
    scared_side = 1.0;
    mesh_surface(place_scared_eye, 48, 8);
    mesh_surface(place_scared_mouth, 12, 120);
}

/* color is the first of the sprite's four, pupil is which of them to use */
void draw_eyes(int pupils, int color, int pupil) {
    COLORGL(1);
    mesh_draw(eyes_model);
    COLORGL(pupil);
    mesh_draw(pupils);
}

int construct_ghost(void) {
    int i, j;
    double alpha, beta;

    /* head */
    /* calulate points for hemisphere head */
    for (i = 0; i < SLICES; i++) {
        for (j = 0; j < STACKS; j++) {
            alpha = j * M_PI / STACKS / 2.0;
            beta = i * 2.0 * M_PI / SLICES;

            head[i][j][X] = RADIUS * cos(alpha) * cos(beta);
            head[i][j][Y] = RADIUS * cos(alpha) * sin(beta);
            head[i][j][Z] = RADIUS * sin(alpha);

            headnormals[i][j][X] = cos(alpha) * cos(beta);
            headnormals[i][j][Y] = cos(alpha) * sin(beta);
            headnormals[i][j][Z] = sin(alpha);
        }
    }

    /* draw head here */
    ghost_head_model = mesh_new();

    /* main bit of hemisphere */
    for (j = 0; j < STACKS - 1; j++) {
        mesh_begin(MESH_QUAD_STRIP);
        for (i = 0; i < SLICES - 1; i++) {
            mesh_normal3fv(headnormals[i][j]);
            mesh_vertex3fv(head[i][j]);
            mesh_normal3fv(headnormals[i][j + 1]);
            mesh_vertex3fv(head[i][j + 1]);
        }
        mesh_normal3fv(headnormals[0][j]);
        mesh_vertex3fv(head[0][j]);
        mesh_normal3fv(headnormals[0][j + 1]);
        mesh_vertex3fv(head[0][j + 1]);
    }

    /* top of hemisphere */
    mesh_begin(MESH_TRIANGLE_FAN);
    mesh_normal3f(0, 0, 1.0);
    mesh_vertex3f(0, 0, RADIUS);
    for (i = SLICES - 1; i >= 0; i--) {
        mesh_normal3fv(headnormals[i][STACKS - 1]);
        mesh_vertex3fv(head[i][STACKS - 1]);
    }
    mesh_normal3fv(headnormals[SLICES - 1][STACKS - 1]);
    mesh_vertex3fv(head[SLICES - 1][STACKS - 1]);

    /* skirt */
    /* calculate points for skirt */
    /* there are eight full waves on the skirt */
    for (i = 0; i < SLICES; i++) {
        alpha = (i * 8 * 2 * M_PI / SLICES) - (M_PI / 2.0);

        skirt[i][X] = head[i][0][X];
        skirt[i][Y] = head[i][0][Y];
        skirt[i][Z] = head[i][0][Z] - (1.0 * RADIUS) + (0.1 * RADIUS * sin(alpha));
    }

    /* draw skirt here */
    /* the skirt is a quad strip stretching from the list of points in the
     * skirt array to the bottom row of the head */

    ghost_skirt_model = mesh_new();
    mesh_begin(MESH_QUAD_STRIP);

    for (i = 0; i < SLICES; i++) {
        mesh_normal3fv(headnormals[i][0]);
        mesh_vertex3fv(skirt[i]);
        mesh_normal3fv(headnormals[i][0]);
        mesh_vertex3fv(head[i][0]);
    }
    mesh_normal3fv(headnormals[0][0]);
    mesh_vertex3fv(skirt[0]);
    mesh_normal3fv(headnormals[0][0]);
    mesh_vertex3fv(head[0][0]);

    eyes_model = mesh_new();
    mesh_sphere(head[SLICES / 15][STACKS / 5][X], head[SLICES / 15][STACKS / 5][Y],
                head[SLICES / 15][STACKS / 5][Z] - (RADIUS / 8.0), GHOST_EYE, SLICES, STACKS);
    mesh_sphere(
        head[SLICES - (SLICES / 15)][STACKS / 5][X], head[SLICES - (SLICES / 15)][STACKS / 5][Y],
        head[SLICES - (SLICES / 15)][STACKS / 5][Z] - (RADIUS / 8.0), GHOST_EYE, SLICES, STACKS);

    pupils_model = new_pupils(0.0, 0.0);
    make_face();

    rotate[32] = rotate[33] = 0.0;   /* to right */
    rotate[34] = rotate[35] = 90.0;  /* down */
    rotate[36] = rotate[37] = 180.0; /* left */
    rotate[38] = rotate[39] = 270.0; /* up */

    return 1;
}

/* eyes color 1 */
/* pupils color 2 */
/* main body color 3 */

void draw_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0, 0.0, GHOST_LIFT);

    /* rotate sprite to point in correct direction */
    matrix_rotate(rotate[sprite], 0.0, 0.0, -1.0);

    /* eyes */
    draw_eyes(pupils_model, color, 2);

    /* main body */
    if (colortable[color + 3] != 0) {
        COLORGL(3);
        mesh_draw(ghost_head_model);
        if (sprite & 0x01) {
            matrix_rotate(360.0 / 16.0, 0.0, 0.0, 1.0);
        }
        mesh_draw(ghost_skirt_model);
    }
    matrix_pop();
    return;
}

/* like a ghost but the main body is in color 2, with a face in color 3. The
 * original always shows its face, whichever way it goes, so turn it to the
 * viewer */
void draw_scared_ghost(int sprite, int color) {
    matrix_push();
    matrix_translate(0.0, 0.0, GHOST_LIFT);
    COLORGL(2);
    mesh_draw(ghost_head_model);

    matrix_push();
    matrix_rotate(render_viewer_angle(), 0.0, 0.0, 1.0);
    COLORGL(3);
    mesh_draw(face_model);
    matrix_pop();

    COLORGL(2);
    if (sprite & 0x01) {
        matrix_rotate(360.0 / 16.0, 0.0, 0.0, 1.0);
    }
    mesh_draw(ghost_skirt_model);
    matrix_pop();
    return;
}
