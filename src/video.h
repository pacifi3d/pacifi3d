/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*******************************************
**** VIDEO.H - Video Hardware Emulation ****
****            Header File             ****
*******************************************/

#ifndef	VIDEO_H
#define VIDEO_H

#include <SDL3/SDL.h>
#include "matrix.h"
#include "render.h"

/*-- Global Variables ------------------------------------------------------*/
extern SDL_Window *window;

/*-- video.c functions ----------------------------------------------------*/
int  video_init(void);
void video_shutdown(void);
int  video_set_mode(int);
void video_draw_screen(void);
void video_save_snapshot(void);
void video_setup(void);
void video_resize( int width, int height );
void video_fullscreen_toggle(void);
void video_leave_fullscreen(void);
void video_maximized(void);
void video_mode_toggle(void);
void video_style_toggle(void);
void video_save_settings(void);
void video_mouse_rot(float xrel, float yrel);
void video_inc_tile(void);
void video_dec_tile(void);
void incframeskip(void);

// void (*blitter)(void);

extern Uint8 tilerom[0x1000];
extern Uint8 spriterom[0x1000];
extern Uint8 prom[0x120];

enum views {CLASSIC, THIRD_PERSON, FIRST_PERSON, CHASE_VIEW, MAX_VIEWS};

/* how far the maze can be dragged, in degrees */
#define MINTILT (-75.0f)
#define MAXTILT 0.0f
#define MINTURN (-90.0f)
#define MAXTURN 90.0f


#define FLIPX    (matrix_scale(-1.0, 1.0, 1.0))
#define FLIPY    (matrix_scale(1.0, -1.0, 1.0))


#endif /* VIDEO_H */

