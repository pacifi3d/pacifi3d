/****************************************
****  pacifi3d.c  - Main Source File  ***
*****************************************/

//-- Include Files -----------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <ctype.h>
#include <string.h>

#include "pacifi3d.h"
#include "z80/Z80.h"
#include "icon.h"
#include "rom.h"
#include "cutscene.h"



//-- Private variables -------------------------------------------------------
static Z80 z80;

/* length of a frame in nanoseconds */
#define FRAMETIME ((Uint64)(REFRESHTIME * SDL_NS_PER_MS))
/* if we fall further behind than this give up on catching up */
#define MAXLAG SDL_MS_TO_NS(50)
static Uint64 next_frame;

static int interrupt_vector=INT_IRQ;

//-- Function Prototypes -----------------------------------------------------
void pacman_reset(void);
void pacman_run(void);
void pacman_shutdown(void);

//----------------------------------------------------------------------------
int main(int argc, char* argv[])
{
    SDL_Surface *icon_surface;
    const char *game = "puckman";
    int i;

    if (argc > 1 && !strcmp(argv[1], "--version")) {
        puts("Pacifi3D " PACIFI3D_VERSION);
        return 0;
    }

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--cutscene")) {
            game = argv[i];
        } else if (++i == argc || !cutscene_choose(argv[i])) {
            fputs("Use --cutscene 1, 2 or 3\n", stderr);
            return 1;
        }
    }

    /* Initialise SDL */
    if(!SDL_Init(SDL_INIT_GAMEPAD)) {
        printf("Could not initialize SDL: %s.\n", SDL_GetError());
        exit(-1);
    }

    /* Displays name and version number */
    puts(VERSION1);
    puts(VERSION2);

    /* Register exit procedure */
    atexit(pacman_shutdown);

    /* memory init */
    memory_init();

    /* Load ROMS */
    load_game(game);

    /* Video init */
    video_init();

    /* Exit procedures run in reverse order, and the OpenGL driver may have
     * just registered its own. Register again so that we shut down first,
     * while the driver is still working. */
    atexit(pacman_shutdown);

    /* set up window icon */
    icon_surface=SDL_LoadBMP_IO(SDL_IOFromConstMem(icon, sizeof(icon)), true);
    if (icon_surface != NULL) {
        SDL_SetSurfaceColorKey(icon_surface, true, SDL_MapSurfaceRGB(icon_surface,0,0,0));
        SDL_SetWindowIcon(window, icon_surface);
        SDL_DestroySurface(icon_surface);
    }

    /* Initialise input */
    input_init();

    /* reset hardware */
    pacman_reset();
    
    /* init sound */
    sound_init();

    /* get time for speed throttle */
    next_frame=SDL_GetTicksNS();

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
 * we woke up, so that late wakeups do not change the average speed. */
static void throttle_speed(void)
{
    Uint64 now = SDL_GetTicksNS();

    next_frame += FRAMETIME;

    if (now < next_frame) {
        SDL_DelayNS(next_frame - now);
    } else if (now - next_frame > MAXLAG) {
        next_frame = now;
    }
}


//----------------------------------------------------------------------------
/* z80 loop */
/* This procedure is called every Z80_VBL_CYCLES by the Z80 emulation */
word LoopZ80(register Z80 *R)
{
    /* go as fast as possible to a chosen cutscene */
    if (cutscene_skip()) {
        processEvents();
        next_frame = SDL_GetTicksNS();
        return interrupt_vector;
    }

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


