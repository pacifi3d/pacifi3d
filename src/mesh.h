/*
 * mesh.h
 *
 * Builds display lists out of as few draw calls as possible.
 *
 * Used like glBegin/glVertex/glEnd, but everything is converted to triangles
 * and gathered into a single draw. Some OpenGL drivers (notably Direct3D 12
 * under WSL) are extremely slow when given thousands of tiny draws.
 */

#ifndef MESH_H
#define MESH_H

#include <SDL3/SDL_opengl.h>

/* mode is GL_QUADS, GL_QUAD_STRIP or GL_TRIANGLE_FAN */
void mesh_begin(GLenum mode);
void mesh_normal3f(float x, float y, float z);
void mesh_normal3fv(const float *n);
void mesh_vertex3f(float x, float y, float z);
void mesh_vertex3fv(const float *v);

/* a whole sphere, does not need mesh_begin */
void mesh_sphere(float x, float y, float z, float radius, int slices, int stacks);

/* Finish the draw. This must be called before any other OpenGL call. */
void mesh_flush(void);

#endif /* MESH_H */
