/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/****************************************
****  pacifi3d.c  - Main Source File  ***
*****************************************/

//-- Include Files -----------------------------------------------------------

#include "pacifi3d.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "android/choose.h"
#include "cutscene.h"
#include "icon.h"
#include "jgz80/z80.h"
#include "options.h"
#include "rom.h"

//-- Private variables -------------------------------------------------------
static z80 cpu;
static int frame_cycles = 0; /* used so far in this frame */

/* length of a frame in nanoseconds */
#define FRAMETIME ((Uint64)(REFRESHTIME * SDL_NS_PER_MS))
/* if we fall further behind than this give up on catching up */
#define MAXLAG SDL_MS_TO_NS(50)
static Uint64 next_frame;

static int interrupt_vector = 0xff;

static bool quitting = false;

//-- Function Prototypes -----------------------------------------------------
static void pacman_run(void);

//----------------------------------------------------------------------------
void fatal_error(const char *format, ...) {
    char message[1024];
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);

    fprintf(stderr, "Error: %s\n", message);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pacifi3D", message, window);
    exit(1);
}

//----------------------------------------------------------------------------
int main(int argc, char *argv[]) {
    SDL_Surface *icon_surface;
    const char *game = options_read(argc, argv);

    /* Initialise SDL */
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        fatal_error("Could not initialize SDL: %s", SDL_GetError());
    }

    /* Displays name and version number */
    puts(VERSION1);
    puts(VERSION2);

    /* Register exit procedure */
    atexit(pacman_shutdown);

    /* memory init */
    memory_init();

    /* Load ROMS */
#ifdef SDL_PLATFORM_ANDROID
    (void)game; /* it plays the one it is given */
    if (!android_load_game()) {
        pacman_shutdown();
        return 0;
    }
#else
    load_game(game);
#endif

    /* Video init */
    video_init(800, 600);

    /* Exit procedures run in reverse order, and the OpenGL driver may have
     * just registered its own. Register again so that we shut down first,
     * while the driver is still working. */
    atexit(pacman_shutdown);

    /* set up window icon */
    icon_surface = SDL_LoadBMP_IO(SDL_IOFromConstMem(icon, sizeof(icon)), true);
    if (icon_surface != NULL) {
        SDL_SetSurfaceColorKey(icon_surface, true, SDL_MapSurfaceRGB(icon_surface, 0, 0, 0));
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
    next_frame = SDL_GetTicksNS();

    /* Enter Z80 loop */
    pacman_run();

    /* Android keeps the program for a while after this, without calling what
     * was registered */
    pacman_shutdown();
    return 0;
}

//----------------------------------------------------------------------------
void pacman_reset(void) {
    z80_init(&cpu);
    memory_connect(&cpu);
}

//----------------------------------------------------------------------------
void pacman_shutdown(void) {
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

void pacman_quit(void) { quitting = true; }

void set_interrupt_vector(int vector) { interrupt_vector = vector; }

double amount_frame_complete(void) {
    double amount = (double)frame_cycles / Z80_VBL_CYCLES;

    return amount > 1.0 ? 1.0 : amount;
}

/* Wait until the next frame is due.
 * Frames are scheduled from the previous deadline rather than from the time
 * we woke up, so that late wakeups do not change the average speed. */
static void throttle_speed(void) {
    Uint64 now = SDL_GetTicksNS();

    next_frame += FRAMETIME;

    if (now < next_frame) {
        SDL_DelayNS(next_frame - now);
    } else if (now - next_frame > MAXLAG) {
        next_frame = now;
    }
}

//----------------------------------------------------------------------------
/* at the end of each frame of the Z80 */
static void end_frame(void) {
    /* go as fast as possible to a chosen cutscene */
    if (cutscene_skip()) {
        processEvents();
        next_frame = SDL_GetTicksNS();
        return;
    }

    /* Call display routine */
    video_draw_screen();

    /* Update Sound */
    sound_update();

    /* Update keys and Joystick */
    processEvents();

    /* Speed Throttle */
    throttle_speed();
}

/* z80 loop */
static void pacman_run(void) {
    while (!quitting) {
        while (frame_cycles < Z80_VBL_CYCLES) frame_cycles += z80_step(&cpu);

        end_frame();
        frame_cycles -= Z80_VBL_CYCLES;

        /* Raise IRQ, which is taken after the next instruction, or the one
         * after that if it was EI. It is lost if interrupts are off. */
        z80_pulse_irq(&cpu, interrupt_vector);
        frame_cycles += z80_step(&cpu);
        if (cpu.iff1) frame_cycles += z80_step(&cpu);
        z80_clr_irq(&cpu);
    }
}
