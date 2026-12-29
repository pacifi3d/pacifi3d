/*
 * render.h
 *
 * Everything that talks to OpenGL. Uses only what OpenGL 3.3 and OpenGL ES 3.0
 * (as found on Android) have in common.
 */

#ifndef RENDER_H
#define RENDER_H

#include <SDL3/SDL.h>

/* a corner of a triangle */
typedef struct {
    float pos[3];
    float normal[3];   /* for lighting, which is not used yet */
} vertex;

/* Creates a window ready for drawing. Returns NULL if OpenGL is missing or too
 * old, and SDL_GetError() says why. */
SDL_Window *render_create_window(const char *title, int w, int h, SDL_WindowFlags flags);
void render_shutdown(void);

/* call at the start, and when the window changes size */
void render_resize(int w, int h);

/* Hands over all of the models, to be drawn by render_triangles */
void render_upload(const vertex *vertices, int vertex_count,
                   const Uint32 *indices, int index_count);

void render_clear(void);
void render_color(float r, float g, float b);
/* draws using the current matrix and color */
void render_triangles(int first_index, int index_count);
/* draws a flat RGBX picture from 0,0 to w,-h, using the current matrix */
void render_picture(const void *pixels, int pixel_w, int pixel_h, float w, float h);

/* copies what was drawn, as RGBA from the bottom row up */
void render_read_pixels(int w, int h, void *pixels);

#endif /* RENDER_H */
