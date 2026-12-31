/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/**
 * PACIFI3D main header file
 **
 * 2005 Fosters
 */

#ifndef PACIFI3D_H
#define PACIFI3D_H

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "memory.h"
#include "rom.h"
#include "video.h"

#define FPS 60.606060
#define REFRESHTIME (1000 / FPS)
#define Z80_VBL_CYCLES ((int)(3072000 / FPS)) /* in each frame */

/*-- Name & version to display on startup -----------------------------------*/
#ifndef VERSION1
#define VERSION1 "PACIFI3D"
#endif
#define VERSION2 "Version " PACIFI3D_VERSION

/*-- functions -------------------------------------------------------------*/

/* Shows an error and quits. There is a window too, as there may be no terminal
 * to see it in. */
SDL_NORETURN void fatal_error(SDL_PRINTF_FORMAT_STRING const char *format, ...)
    SDL_PRINTF_VARARG_FUNC(1);

void pacman_reset(void);
void pacman_shutdown(void);
void pacman_quit(void); /* at the end of this frame */
void set_interrupt_vector(int);

void sound_init(void);
void sound_stop(void);
void sound_update(void);
void sound_toggle(void);
/* for the game to change the sound chip */
void sound_enable(bool on);
void sound_register(int reg, Uint8 value);

/* how far through the current frame the Z80 is, from 0.0 to 1.0 */
double amount_frame_complete(void);

#endif /* PACIFI3D_H */
