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

#include "rom.h"
#include "video.h"
#include "input.h"
#include "memory.h"

#define FPS 60.606060
#define REFRESHTIME (1000/FPS)
#define Z80_VBL_CYCLES ((int)(3072000/FPS))    /* in each frame */

/*-- Name & version to display on startup -----------------------------------*/
#ifndef VERSION1
#define VERSION1 "PACIFI3D"
#endif
#define VERSION2 "Version " PACIFI3D_VERSION

/*-- functions -------------------------------------------------------------*/

void pacman_reset(void);
void pacman_shutdown(void);
void set_interrupt_vector(int);

void sound_init(void);
void sound_stop(void);
void sound_update(void);
void sound_toggle(void);
void sound_write(const Sint16 *data, int count);
int sound_frame_length(void);

#endif /* PACIFI3D_H */
