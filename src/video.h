/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*******************************************
**** VIDEO.H - Video Hardware Emulation ****
****            Header File             ****
*******************************************/

#ifndef VIDEO_H
#define VIDEO_H

#include <SDL3/SDL.h>

#include "matrix.h"
#include "render.h"

/*-- Global Variables ------------------------------------------------------*/
extern SDL_Window *window;
extern int display_mode; /* one of the views below */

/*-- video.c functions ----------------------------------------------------*/
void video_init(int w, int h); /* size of the window */
void video_shutdown(void);
void video_draw_screen(void);
void video_save_snapshot(void);
void video_resize(int width, int height);
void video_fullscreen_toggle(void);
void video_leave_fullscreen(void);
void video_maximized(void);
void video_mode_toggle(void);
void video_style_toggle(void);
void video_save_settings(void);
void video_mouse_rot(double xrel, double yrel);
render_material_type tile_material(int tile);
void video_inc_tile(void);
void video_dec_tile(void);
/* The credits shown on the screen, with free play as one. -1 if it doesn't show
 * any, as while playing. */
int video_credits(void);

extern Uint8 tilerom[0x1000];
extern Uint8 spriterom[0x1000];
extern Uint8 prom[0x120];

enum views { CLASSIC, THIRD_PERSON, FIRST_PERSON, CHASE_VIEW, MAX_VIEWS };

/* how far the maze can be dragged, in degrees */
#define MINTILT (-75.0)
#define MAXTILT 0.0
#define MINTURN (-90.0)
#define MAXTURN 90.0

#define FLIPX (matrix_scale(-1.0, 1.0, 1.0))
#define FLIPY (matrix_scale(1.0, -1.0, 1.0))

#endif /* VIDEO_H */
