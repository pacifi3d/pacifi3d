/*
 * mesh.c
 *
 * Builds display lists out of as few draw calls as possible.
 */

#include <SDL3/SDL.h>
#include "mesh.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    float normal[3];
    float pos[3];
} vertex;

static GLenum prim;          /* primitive being converted */
static int count;            /* vertices so far in this primitive */
static vertex held[4];       /* vertices still needed */
static float normal[3] = {0.0f, 0.0f, 1.0f};
static int drawing = 0;      /* inside glBegin */


static void triangle(int a, int b, int c) {
    const int index[3] = {a, b, c};
    int i;

    if (!drawing) {
        glBegin(GL_TRIANGLES);
        drawing = 1;
    }
    for (i=0; i<3; i++) {
        glNormal3fv(held[index[i]].normal);
        glVertex3fv(held[index[i]].pos);
    }
}


void mesh_begin(GLenum mode) {
    prim = mode;
    count = 0;
}


void mesh_normal3f(float x, float y, float z) {
    normal[0] = x;
    normal[1] = y;
    normal[2] = z;
}


void mesh_normal3fv(const float *n) {
    mesh_normal3f(n[0], n[1], n[2]);
}


void mesh_vertex3f(float x, float y, float z) {
    vertex v;

    v.normal[0] = normal[0];
    v.normal[1] = normal[1];
    v.normal[2] = normal[2];
    v.pos[0] = x;
    v.pos[1] = y;
    v.pos[2] = z;

    switch (prim) {
        case GL_QUADS:
            held[count % 4] = v;
            if (count % 4 == 3) {
                triangle(0, 1, 2);
                triangle(0, 2, 3);
            }
            break;

        case GL_QUAD_STRIP:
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

        case GL_TRIANGLE_FAN:
            if (count > 2) held[1] = held[2];
            held[count < 2 ? count : 2] = v;
            if (count >= 2) triangle(0, 1, 2);
            break;

        default:
            break;
    }
    count++;
}


void mesh_vertex3fv(const float *v) {
    mesh_vertex3f(v[0], v[1], v[2]);
}


void mesh_sphere(float x, float y, float z, float radius, int slices, int stacks) {
    int i, j, k;

    for (i=0; i<stacks; i++) {
        mesh_begin(GL_QUAD_STRIP);
        for (j=0; j<=slices; j++) {
            double beta = (j % slices) * 2.0 * M_PI / slices;
            for (k=0; k<2; k++) {
                double alpha = (i + k) * M_PI / stacks;
                float nx = sin(alpha) * cos(beta);
                float ny = sin(alpha) * sin(beta);
                float nz = cos(alpha);

                mesh_normal3f(nx, ny, nz);
                mesh_vertex3f(x + radius*nx, y + radius*ny, z + radius*nz);
            }
        }
    }
}


void mesh_flush(void) {
    if (drawing) {
        glEnd();
        drawing = 0;
    }
}
