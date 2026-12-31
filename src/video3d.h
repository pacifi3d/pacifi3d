/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

#ifndef _VIDEO3D_
#define _VIDEO3D_

#include "render.h"

/* use more detail for a sprite */
#ifdef SPRITE
#define SLICES 128
#define STACKS 32
#else
#define SLICES 16
#define STACKS 16
#endif

/* parts of a point */
enum { X, Y, Z };

/* of Pac-Man and the ghosts */
#define RADIUS 8.0

extern double colors[0x10][3];
extern double glcolors[0x80][3];
extern int colortable[0x80];
extern Uint32 paldata[0x10];
extern Uint32 paldata2[0x80];
extern Uint8 tiles[256][8][8]; /* the color, 0 to 3, of each pixel */
extern Uint8 sprites[64][16][16];
#define COLORGL(col) \
    render_color(glcolors[color + col][0], glcolors[color + col][1], glcolors[color + col][2])

/* 3d object construction */
void init_pacman_3d_objs(void);
void construct_ghost(void);
void construct_pacman(void);

/* drawing functs */
void draw_3d_tile(int tile, int color);
void draw_3d_sprite(int sprite, int color);
void draw_floor(void);

void draw_ghost(int sprite, int color);
void draw_scared_ghost(int sprite, int color);
void draw_pacman(int sprite, int color);

/* parts shared by ghosts */
#define GHOST_LIFT 1.0 /* so the bottom of the sheet is level with Pac-Man */
extern int ghost_head_model, ghost_skirt_model;
int new_pupils(double turn, double tilt);
void draw_eyes(int pupils, int color, int pupil);

/* the ghost that tears its sheet */
void construct_torn_ghost(void);
void draw_torn_ghost(int sprite, int color);
void draw_patched_ghost(int sprite, int color);
void draw_bare_ghost(int sprite, int color);
void draw_dragged_sheet(int sprite, int color);
#define IS_NAIL(tile) ((tile) >= 96 && (tile) <= 109)
void draw_nail(int tile, int color);

/* cherry, strawberry, orange, bell, apple, melon, Galaxian and key */
#define FRUITS 8
#define IS_FRUIT(sprite) ((sprite) < FRUITS)
void construct_fruit(void);
void draw_fruit(int sprite, int color);
extern double fruit_turn; /* degrees, goes on each time it is drawn */

/* the giant Pac-Man is made of four sprites, and is drawn whole for any of them */
#define IS_BIG_PACMAN(sprite) ((sprite) >= 16 && (sprite) <= 27)
void big_pacman_middle(int sprite, double *x, double *y);
void draw_big_pacman(int sprite, int color);

#endif
