/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * mesh.h
 *
 * Builds the 3D models. They are all made at the start, then kept together on
 * the graphics card.
 *
 *   model = mesh_new();
 *   mesh_begin(MESH_QUADS);     as many times as needed
 *   mesh_normal3f(...);
 *   mesh_vertex3f(...);
 *   ...
 *   mesh_upload();              once, after making every model
 *   mesh_draw(model);
 */

#ifndef MESH_H
#define MESH_H

/* how vertices join up */
typedef enum {
    MESH_QUADS,       /* every four make a separate quad */
    MESH_QUAD_STRIP,  /* every two make a quad with the two before */
    MESH_TRIANGLE_FAN /* triangles that all share the first vertex */
} mesh_shape;

/* start a new model, and finish the last one */
int mesh_new(void);

void mesh_begin(mesh_shape shape);
void mesh_normal3f(double x, double y, double z);
void mesh_normal3fv(const double *n);
void mesh_vertex3f(double x, double y, double z);
void mesh_vertex3fv(const double *v);

/* a whole sphere, does not need mesh_begin */
void mesh_sphere(double x, double y, double z, double radius, int slices, int stacks);

/* any curved surface: place gives a point for u and v, which both go from 0 to 1 */
typedef void (*mesh_place)(double u, double v, double *point);
void mesh_surface(mesh_place place, int across, int down);

/* a smooth line through evenly spaced heights, t is from 0 to points-1 */
double smooth(const double *at, int points, double t);

void mesh_upload(void);
void mesh_draw(int model);

#endif /* MESH_H */
