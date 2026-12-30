/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * matrix.h
 *
 * The current position, rotation and scale for drawing. Works like OpenGL's
 * old matrix stack: each change applies before those already made.
 */

#ifndef MATRIX_H
#define MATRIX_H

/* 4x4, stored by column as OpenGL expects */
typedef struct {
    double m[16];
} matrix;

void matrix_identity(void);
void matrix_push(void);
void matrix_pop(void);
void matrix_translate(double x, double y, double z);
void matrix_scale(double x, double y, double z);
/* degrees anticlockwise, around the line from 0,0,0 to x,y,z */
void matrix_rotate(double angle, double x, double y, double z);

const matrix *matrix_current(void);

/* result must not be a or b */
void matrix_multiply(matrix *result, const matrix *a, const matrix *b);
void matrix_frustum(matrix *result, double left, double right, double bottom, double top,
                    double near_z, double far_z);

#endif /* MATRIX_H */
