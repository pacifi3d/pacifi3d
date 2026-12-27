/****************************************
****  pacifi3d.c  - Main Source File  ***
*****************************************/

//-- Include Files -----------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>

#include "SDL.h"
#include <ctype.h>
#include <string.h>

#include "pacifi3d.h"
#include "z80/Z80.h"
#include "icon.h"
#include "rom.h"



//-- Private variables -------------------------------------------------------
static Z80 z80;

/* if we fall further behind than this (ms) give up on catching up */
#define MAXLAG 50
static Uint32 next_frame;

static int interrupt_vector=INT_IRQ;

//-- Function Prototypes -----------------------------------------------------
void pacman_reset(void);
void pacman_run(void);
void pacman_shutdown(void);

//----------------------------------------------------------------------------
int main(int argc, char* argv[])
{
    SDL_RWops *iconfp;
    SDL_Surface *icon_surface;

    /* Initialise SDL */
    if((SDL_Init(SDL_INIT_JOYSTICK)==-1)) {
        printf("Could not initialize SDL: %s.\n", SDL_GetError());
        exit(-1);
    }

    /* Displays version number, date and time */
    puts(VERSION1);
    puts(VERSION2);

    /* Register exit procedure */
    atexit(pacman_shutdown);

    /* memory init */
    memory_init();

    /* Load ROMS */
    if (argc > 1) {
        load_game(argv[1]);
    } else {
        load_game("puckman");
    }

    /* Video init */
    video_init();

    /* Exit procedures run in reverse order, and the OpenGL driver may have
     * just registered its own. Register again so that we shut down first,
     * while the driver is still working. */
    atexit(pacman_shutdown);

    /* set up window icon */
    iconfp=SDL_RWFromMem((void*)icon, sizeof(icon));
    icon_surface=SDL_LoadBMP_RW(iconfp,0);
    SDL_SetColorKey(icon_surface, SDL_SRCCOLORKEY, SDL_MapRGB(icon_surface->format,0,0,0));

    SDL_WM_SetIcon(icon_surface,NULL);

    /* set window title */
    SDL_WM_SetCaption(VERSION1,VERSION1);

    /* Initialise input */
    input_init();

    /* reset hardware */
    pacman_reset();
    
    /* init sound */
    sound_init();

    /* get time for speed throttle */
    next_frame=SDL_GetTicks();

    /* Enter Z80 loop */
    z80.IAutoReset=1;
    z80.IPeriod=(int)(Z80_VBL_CYCLES);
    RunZ80(&z80);

    return 0;
}


//----------------------------------------------------------------------------
void pacman_reset(void)
{
    ResetZ80(&z80);
}

//----------------------------------------------------------------------------
void pacman_shutdown(void)
{
    static int done = 0;

    /* registered with atexit more than once */
    if (done) return;
    done = 1;

    // Close everything and free memory
    input_shutdown();
    video_shutdown();
    sound_stop();

    printf("pacman: System Shutdown.\n");

    SDL_Quit();
}


void set_interrupt_vector(int vector) 
{
    interrupt_vector=vector;
}


/* how far through the current frame the Z80 is, from 0.0 to 1.0 */
float amount_frame_complete(void) {
   int remaining = z80.ICount;
   float amount;

   /* for one instruction after EI the real count is held in IBackup */
   if (z80.IFF & IFF_EI) remaining += z80.IBackup - 1;

   amount = (Z80_VBL_CYCLES - remaining) / Z80_VBL_CYCLES;
   if (amount < 0.0f) return 0.0f;
   if (amount > 1.0f) return 1.0f;
   return amount;
}


/* Wait until the next frame is due.
 * Frames are scheduled from the previous deadline rather than from the time
 * we woke up, and the fraction of a millisecond is carried over, so that
 * rounding and late wakeups do not change the average speed. */
static void throttle_speed(void)
{
    static double fraction = 0.0;
    Uint32 step;
    Sint32 remaining;

    fraction += REFRESHTIME;
    step = (Uint32)fraction;
    fraction -= step;
    next_frame += step;

    remaining = (Sint32)(next_frame - SDL_GetTicks());
    if (remaining > 0) {
        SDL_Delay(remaining);
    } else if (remaining < -MAXLAG) {
        next_frame = SDL_GetTicks();
    }
}


//----------------------------------------------------------------------------
/* z80 loop */
/* This procedure is called every Z80_VBL_CYCLES by the Z80 emulation */
word LoopZ80(register Z80 *R)
{
    /* Call display routine */
    video_draw_screen();

    /* Update Sound */
    sound_update();

    /* Update keys and Joystick */
    processEvents();

    /* Speed Throttle */
    throttle_speed();
    
    /* raise IRQ */
    return interrupt_vector;
}


