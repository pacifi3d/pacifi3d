/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * matrix.c
 *
 * The current position, rotation and scale for drawing.
 */

#include "matrix.h"

#include <SDL3/SDL.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MAXDEPTH 16

static matrix stack[MAXDEPTH] = {{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
static int depth = 0;

void matrix_multiply(matrix *result, const matrix *a, const matrix *b) {
    int row, col;

    for (col = 0; col < 4; col++) {
        for (row = 0; row < 4; row++) {
            result->m[col * 4 + row] =
                a->m[row] * b->m[col * 4] + a->m[4 + row] * b->m[col * 4 + 1] +
                a->m[8 + row] * b->m[col * 4 + 2] + a->m[12 + row] * b->m[col * 4 + 3];
        }
    }
}

void matrix_identity(void) {
    static const matrix identity = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

    stack[depth] = identity;
}

void matrix_push(void) {
    SDL_assert(depth < MAXDEPTH - 1);
    stack[depth + 1] = stack[depth];
    depth++;
}

void matrix_pop(void) {
    SDL_assert(depth > 0);
    depth--;
}

void matrix_translate(float x, float y, float z) {
    float *m = stack[depth].m;
    int i;

    for (i = 0; i < 4; i++) {
        m[12 + i] += m[i] * x + m[4 + i] * y + m[8 + i] * z;
    }
}

void matrix_scale(float x, float y, float z) {
    float *m = stack[depth].m;
    int i;

    for (i = 0; i < 4; i++) {
        m[i] *= x;
        m[4 + i] *= y;
        m[8 + i] *= z;
    }
}

void matrix_rotate(float angle, float x, float y, float z) {
    float length = sqrtf(x * x + y * y + z * z);
    float c = cos(angle * M_PI / 180.0);
    float s = sin(angle * M_PI / 180.0);
    float t = 1.0f - c;
    matrix before = stack[depth];
    matrix r;

    x /= length;
    y /= length;
    z /= length;

    r.m[0] = x * x * t + c;
    r.m[4] = x * y * t - z * s;
    r.m[8] = x * z * t + y * s;
    r.m[12] = 0;
    r.m[1] = y * x * t + z * s;
    r.m[5] = y * y * t + c;
    r.m[9] = y * z * t - x * s;
    r.m[13] = 0;
    r.m[2] = z * x * t - y * s;
    r.m[6] = z * y * t + x * s;
    r.m[10] = z * z * t + c;
    r.m[14] = 0;
    r.m[3] = 0;
    r.m[7] = 0;
    r.m[11] = 0;
    r.m[15] = 1;

    matrix_multiply(&stack[depth], &before, &r);
}

const matrix *matrix_current(void) { return &stack[depth]; }

void matrix_frustum(matrix *result, float left, float right, float bottom, float top, float near_z,
                    float far_z) {
    matrix r = {{0}};

    r.m[0] = 2 * near_z / (right - left);
    r.m[5] = 2 * near_z / (top - bottom);
    r.m[8] = (right + left) / (right - left);
    r.m[9] = (top + bottom) / (top - bottom);
    r.m[10] = -(far_z + near_z) / (far_z - near_z);
    r.m[11] = -1;
    r.m[14] = -2 * far_z * near_z / (far_z - near_z);
    *result = r;
}
