/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * pac.c
 *
 * OpenGL 3D model of pacman
 *
 * Pacman is 2 * RADIUS wide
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

enum { X, Y, Z } axes;

static int pacman_models[64];
static int mouth_models[64];
static float turn_z[64], turn_y[64];

static float mesh[SLICES][STACKS][3];
static float normals[SLICES][STACKS][3];

static void generate_pacman(int sprite, float mouth_angle, float rotz, float roty) {
    int i, j;
    int offset = mouth_angle / 360.0 * SLICES / 2.0;
    double beta;

    turn_z[sprite] = rotz;
    turn_y[sprite] = roty;

    pacman_models[sprite] = mesh_new();

    /* main bit of sphere */
    for (j = 0; j < STACKS - 1; j++) {
        mesh_begin(MESH_QUAD_STRIP);
        for (i = offset; i < SLICES - offset; i++) {
            mesh_normal3fv(normals[i][j + 1]);
            mesh_vertex3fv(mesh[i][j + 1]);
            mesh_normal3fv(normals[i][j]);
            mesh_vertex3fv(mesh[i][j]);
        }
        mesh_normal3fv(normals[i % SLICES][j + 1]);
        mesh_vertex3fv(mesh[i % SLICES][j + 1]);
        mesh_normal3fv(normals[i % SLICES][j]);
        mesh_vertex3fv(mesh[i % SLICES][j]);
    }

    /* top of sphere */
    mesh_begin(MESH_TRIANGLE_FAN);
    mesh_normal3f(0, 1.0, 0);
    mesh_vertex3f(0, RADIUS, 0);
    for (i = offset; i < SLICES - offset; i++) {
        mesh_normal3fv(normals[i][STACKS - 1]);
        mesh_vertex3fv(mesh[i][STACKS - 1]);
    }
    mesh_normal3fv(normals[i % SLICES][STACKS - 1]);
    mesh_vertex3fv(mesh[i % SLICES][STACKS - 1]);

    mouth_models[sprite] = mesh_new();

    /* inside mouth */
    if (offset > 0 && offset < SLICES) {
        /* two half circles, each facing the open space between them */
        beta = offset * 2.0 * M_PI / SLICES;

        mesh_begin(MESH_TRIANGLE_FAN);
        mesh_normal3f(sin(beta), 0, -cos(beta));
        mesh_vertex3f(0, 0, 0);
        for (j = 0; j < STACKS; j++) {
            mesh_vertex3fv(mesh[offset][j]);
        }
        mesh_vertex3f(0, RADIUS, 0);

        mesh_begin(MESH_TRIANGLE_FAN);
        mesh_normal3f(sin(beta), 0, cos(beta));
        mesh_vertex3f(0, 0, 0);
        for (j = 0; j < STACKS; j++) {
            mesh_vertex3fv(mesh[SLICES - offset][j]);
        }
        mesh_vertex3f(0, RADIUS, 0);
    }
}

int construct_pacman(void) {
    int i, j;
    double alpha, beta;

    /* calulate points for sphere */
    for (i = 0; i < SLICES; i++) {
        for (j = 0; j < STACKS; j++) {
            alpha = (j * M_PI / STACKS) - (M_PI / 2.0);
            beta = i * 2.0 * M_PI / SLICES;

            mesh[i][j][X] = RADIUS * cos(alpha) * cos(beta);
            mesh[i][j][Y] = RADIUS * sin(alpha);
            mesh[i][j][Z] = RADIUS * cos(alpha) * sin(beta);

            normals[i][j][X] = cos(alpha) * cos(beta);
            normals[i][j][Y] = sin(alpha);
            normals[i][j][Z] = cos(alpha) * sin(beta);
        }
    }

    /* regular pacman */
    generate_pacman(44, 120.0, 0.0, 0.0);   /* wide left */
    generate_pacman(45, 120.0, -90.0, 0.0); /* wide down */
    generate_pacman(46, 60.0, 0.0, 0.0);    /* narrow left */
    generate_pacman(47, 60.0, -90.0, 0.0);  /* narrow down */
    generate_pacman(48, 0.0, 0.0, 0.0);     /* whole */

    /* dieing animation */
    generate_pacman(52, (360.0 / 11.0) * 1.0, 0.0, -90.0);
    generate_pacman(53, (360.0 / 11.0) * 2.0, 0.0, -90.0);
    generate_pacman(54, (360.0 / 11.0) * 3.0, 0.0, -90.0);
    generate_pacman(55, (360.0 / 11.0) * 4.0, 0.0, -90.0);
    generate_pacman(56, (360.0 / 11.0) * 5.0, 0.0, -90.0);
    generate_pacman(57, (360.0 / 11.0) * 6.0, 0.0, -90.0);
    generate_pacman(58, (360.0 / 11.0) * 7.0, 0.0, -90.0);
    generate_pacman(59, (360.0 / 11.0) * 8.0, 0.0, -90.0);
    generate_pacman(60, (360.0 / 11.0) * 9.0, 0.0, -90.0);
    generate_pacman(61, (360.0 / 11.0) * 10.0, 0.0, -90.0);
    generate_pacman(62, (360.0 / 11.0) * 11.0, 0.0, -90.0);

    return 1;
}

/* yellow is a different one of the sprite's four colors for the giant */
static void draw_model(int sprite, const float *yellow) {
    matrix_push();
    matrix_rotate(turn_z[sprite], 0.0, 0.0, 1.0);
    matrix_rotate(turn_y[sprite], 0.0, 1.0, 0.0);

    render_color(yellow[0], yellow[1], yellow[2]);
    mesh_draw(pacman_models[sprite]);

    /* temporarily color red */
    render_color(1.0, 0.0, 0.0);
    mesh_draw(mouth_models[sprite]);

    matrix_pop();
}

void draw_pacman(int sprite, int color) { draw_model(sprite, glcolors[color + 3]); }

/* from the middle of one of the four sprites to the middle of the giant */
void big_pacman_middle(int sprite, float *x, float *y) {
    *x = (sprite & 1) ? -RADIUS : RADIUS; /* top left, top right, */
    *y = (sprite & 2) ? RADIUS : -RADIUS; /* bottom left, bottom right */
}

void draw_big_pacman(int sprite, int color) {
    /* wide, narrow and whole, the same as the regular one */
    static const int same[] = {44, 46, 48};
    float x, y;

    big_pacman_middle(sprite, &x, &y);

    matrix_push();
    matrix_translate(x, y, RADIUS); /* stands on the same floor */
    matrix_scale(2.0, 2.0, 2.0);
    draw_model(same[(sprite - 16) / 4], glcolors[color + 1]);
    matrix_pop();
}
