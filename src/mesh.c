/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * mesh.c
 *
 * Builds the 3D models.
 */

#include "mesh.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>

#include "pacifi3d.h"
#include "render.h"

/* 256 tiles and 64 sprites in 4 colors, Pac-Man, ghosts, fruit and pills */
#define MAXMODELS 1400

static int first_index[MAXMODELS + 1]; /* each model ends where the next starts */
static int models = 0;

static vertex *vertices = NULL;
static Uint32 *indices = NULL;
static int vertex_count = 0, vertex_space = 0;
static int index_count = 0, index_space = 0;

static mesh_shape shape; /* shape being converted to triangles */
static int count;        /* vertices so far in this shape */
static Uint32 held[4];   /* vertices still needed */
static double normal[3] = {0.0, 0.0, 1.0};

/* make room for more, doubling the space each time */
static void *grow(void *list, int needed, int *space, size_t size) {
    if (needed <= *space) return list;
    *space = SDL_max(4096, *space * 2);
    list = realloc(list, *space * size);
    if (list == NULL) fatal_error("Out of memory");
    return list;
}

static void triangle(int a, int b, int c) {
    indices = grow(indices, index_count + 3, &index_space, sizeof(*indices));
    indices[index_count++] = held[a];
    indices[index_count++] = held[b];
    indices[index_count++] = held[c];
}

int mesh_new(void) {
    SDL_assert_release(models < MAXMODELS);
    first_index[models] = index_count;
    first_index[models + 1] = index_count;
    return models++;
}

void mesh_begin(mesh_shape new_shape) {
    shape = new_shape;
    count = 0;
}

void mesh_normal3f(double x, double y, double z) {
    normal[0] = x;
    normal[1] = y;
    normal[2] = z;
}

void mesh_normal3fv(const double *n) { mesh_normal3f(n[0], n[1], n[2]); }

void mesh_vertex3f(double x, double y, double z) {
    vertex *new_vertex;
    Uint32 v = vertex_count;

    vertices = grow(vertices, vertex_count + 1, &vertex_space, sizeof(*vertices));
    new_vertex = &vertices[vertex_count++];
    new_vertex->normal[0] = normal[0];
    new_vertex->normal[1] = normal[1];
    new_vertex->normal[2] = normal[2];
    new_vertex->pos[0] = x;
    new_vertex->pos[1] = y;
    new_vertex->pos[2] = z;

    switch (shape) {
        case MESH_QUADS:
            held[count % 4] = v;
            if (count % 4 == 3) {
                triangle(0, 1, 2);
                triangle(0, 2, 3);
            }
            break;

        case MESH_QUAD_STRIP:
            /* each pair after the first makes a quad with the pair before */
            if (count >= 4 && count % 2 == 0) {
                held[0] = held[2];
                held[1] = held[3];
            }
            held[count < 2 ? count : 2 + count % 2] = v;
            if (count >= 3 && count % 2 == 1) {
                triangle(0, 1, 3);
                triangle(0, 3, 2);
            }
            break;

        case MESH_TRIANGLE_FAN:
            if (count > 2) held[1] = held[2];
            held[count < 2 ? count : 2] = v;
            if (count >= 2) triangle(0, 1, 2);
            break;
    }
    count++;
    first_index[models] = index_count;
}

void mesh_vertex3fv(const double *v) { mesh_vertex3f(v[0], v[1], v[2]); }

void mesh_sphere(double x, double y, double z, double radius, int slices, int stacks) {
    int i, j, k;

    for (i = 0; i < stacks; i++) {
        mesh_begin(MESH_QUAD_STRIP);
        for (j = 0; j <= slices; j++) {
            double beta = (j % slices) * 2.0 * SDL_PI_D / slices;
            for (k = 0; k < 2; k++) {
                double alpha = (i + k) * SDL_PI_D / stacks;
                double nx = sin(alpha) * cos(beta);
                double ny = sin(alpha) * sin(beta);
                double nz = cos(alpha);

                mesh_normal3f(nx, ny, nz);
                mesh_vertex3f(x + radius * nx, y + radius * ny, z + radius * nz);
            }
        }
    }
}

/* a smooth line through evenly spaced heights, t is from 0 to points-1 */
double smooth(const double *at, int points, double t) {
    int i = SDL_clamp((int)t, 0, points - 2);
    double f = t - i;
    double b = at[i], c = at[i + 1];
    double a = i > 0 ? at[i - 1] : 2.0 * b - c;
    double d = i < points - 2 ? at[i + 2] : 2.0 * c - b;

    return b +
           0.5 * f * (c - a + f * (2.0 * a - 5.0 * b + 4.0 * c - d + f * (3.0 * (b - c) + d - a)));
}

/* at right angles to the slopes in both directions, false if there aren't two */
static bool surface_normal(mesh_place place, double u, double v) {
    const double step = 0.002;
    double a[3], b[3], c[3], d[3], n[3], length;
    int i;

    place(SDL_max(u - step, 0.0), v, a);
    place(SDL_min(u + step, 1.0), v, b);
    place(u, SDL_max(v - step, 0.0), c);
    place(u, SDL_min(v + step, 1.0), d);
    for (i = 0; i < 3; i++) {
        a[i] = b[i] - a[i];
        c[i] = d[i] - c[i];
    }
    n[0] = a[1] * c[2] - a[2] * c[1];
    n[1] = a[2] * c[0] - a[0] * c[2];
    n[2] = a[0] * c[1] - a[1] * c[0];
    length = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (length < 1e-7) return false;
    mesh_normal3f(n[0] / length, n[1] / length, n[2] / length);
    return true;
}

static void surface_vertex(mesh_place place, double u, double v) {
    double p[3];

    /* where it comes to a point, use the slope just beside it */
    if (!surface_normal(place, u, v) && !surface_normal(place, u, v < 0.5 ? v + 0.01 : v - 0.01)) {
        mesh_normal3f(0.0, 0.0, 1.0);
    }
    place(u, v, p);
    mesh_vertex3fv(p);
}

void mesh_surface(mesh_place place, int across, int down) {
    int i, j;

    for (j = 0; j < down; j++) {
        mesh_begin(MESH_QUAD_STRIP);
        for (i = 0; i <= across; i++) {
            surface_vertex(place, (double)i / across, (double)j / down);
            surface_vertex(place, (double)i / across, (double)(j + 1) / down);
        }
    }
}

void mesh_upload(void) {
    render_upload(vertices, vertex_count, indices, index_count);
    free(vertices);
    free(indices);
    vertices = NULL;
    indices = NULL;
    vertex_space = index_space = 0;
}

void mesh_draw(int model) {
    int size = first_index[model + 1] - first_index[model];

    /* many tiles don't use every color */
    if (size > 0) render_triangles(first_index[model], size);
}
