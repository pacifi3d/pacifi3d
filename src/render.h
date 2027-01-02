/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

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
    float normal[3]; /* the way it faces */
} vertex;

/* Creates a window ready for drawing. Returns NULL if OpenGL is missing or too
 * old, and SDL_GetError() says why. */
SDL_Window *render_create_window(const char *title, int w, int h, SDL_WindowFlags flags);
void render_shutdown(void);

/* how the scene is lit */
typedef enum {
    STYLE_FLAT,   /* plain colors, as in 2005 */
    STYLE_SHADED, /* soft light from above */
    STYLE_SHINY,  /* the same with highlights */
    STYLE_NIGHT,  /* dark, with everything giving off its own light */
    STYLE_NEON,   /* dark, with glowing walls */
    MAX_STYLES
} render_style_type;

/* what is being drawn */
typedef enum {
    MATERIAL_TEXT, /* always plain */
    MATERIAL_WALL,
    MATERIAL_SPRITE, /* things that glow at night, pills included */
    MATERIAL_FLOOR
} render_material_type;

#define MAXLAMPS 5

/* Width that is always in view, compared to the usual height. Windows narrower than
 * this see further up and down instead. */
#define RENDER_MINRATIO 1.25

/* call at the start, and when the window changes size */
void render_resize(int w, int h);

/* Hands over all of the models, to be drawn by render_triangles */
void render_upload(const vertex *vertices, int vertex_count, const Uint32 *indices,
                   int index_count);

/* Start a frame. Models go between these, and the flat picture after both. */
void render_begin(render_style_type style);
/* glow is the strength of the neon style's glow, and reach is how far it goes */
void render_finish(double glow, double reach);

void render_color(double r, double g, double b);

/* Lights are placed using the current matrix, so set them after the view */
void render_sun(double x, double y, double z); /* direction towards it */
void render_lamps_off(void);
void render_lamp(double x, double y, double z, double r, double g, double b);
void render_material(render_material_type material);

/* draws using the current matrix, color and material */
void render_triangles(int first_index, int index_count);
/* which way the viewer is from what is being drawn, in degrees around it */
double render_viewer_angle(void);
/* draws a flat RGBX picture from 0,0 to w,-h, using the current matrix */
void render_picture(const void *pixels, int pixel_w, int pixel_h, double w, double h);

/* An RGBA picture with transparency, placed in pixels from the top left of the
 * window */
void render_overlay(const void *pixels, int pixel_w, int pixel_h, double x, double y, double w,
                    double h);

/* copies what was drawn, as RGBA from the bottom row up */
void render_read_pixels(int w, int h, void *pixels);

#endif /* RENDER_H */
