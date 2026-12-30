/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * cutscene.c
 *
 * Changes the game's memory to say that a level has been finished. The game
 * then goes on to the scene by itself.
 */

#include <stdio.h>

#include "cutscene.h"
#include "input.h"
#include "memory.h"

/* where the game keeps things */
#define MAINSTATE  0x4e00     /* one of the below */
#define LEVELSTATE 0x4e04
#define SCENE1     0x4e06     /* how far through each scene, 0 if not playing */
#define SCENE2     0x4e07
#define SCENE3     0x4e08
#define PILLSEATEN 0x4e0e
#define LEVEL      0x4e13     /* the first is 0 */
#define CREDITS    0x4e6e

#define DEMO       1          /* main states */
#define COININ     2
#define PLAYING    3

#define MOVING     3          /* level state while Pac-Man can move */

#define ALLPILLS   244

/* give up after a minute of the game's time */
#define MAXFRAMES  3600
/* memory is tested on starting, so wait for the demo to be there for a while */
#define SETTLED    30

static enum {OFF, DEMO_WAIT, START_WAIT, LEVEL_WAIT, SCENE_WAIT} step = OFF;
static Uint8 level;
static int frames = 0, settled = 0;


bool cutscene_choose(const char *scene) {
    static const Uint8 levels[] = {1, 4, 8};   /* each follows one of these */

    if (scene[0] < '1' || scene[0] > '3' || scene[1] != 0) return false;
    level = levels[scene[0] - '1'];
    step = DEMO_WAIT;
    return true;
}


static void finish(void) {
    input_start(false);
    step = OFF;
}


bool cutscene_skip(void) {
    Uint8 state;

    if (step == OFF) return false;

    if (++frames > MAXFRAMES) {
        fprintf(stderr, "Could not get to the cutscene in this version of the game\n");
        finish();
        return false;
    }

    switch (step) {
        case DEMO_WAIT:
            /* free play goes straight to waiting for start */
            state = memory[MAINSTATE];
            settled = (state == DEMO || state == COININ) ? settled + 1 : 0;
            if (settled >= SETTLED) {
                if (state == DEMO) memory[CREDITS] = 1;
                step = START_WAIT;
            }
            break;

        case START_WAIT:
            /* press and release, until it is noticed */
            input_start(memory[MAINSTATE] == COININ && (frames & 16));
            if (memory[MAINSTATE] == PLAYING) {
                input_start(false);
                step = LEVEL_WAIT;
            }
            break;

        case LEVEL_WAIT:
            if (memory[LEVELSTATE] == MOVING) {
                memory[LEVEL] = level;
                memory[PILLSEATEN] = ALLPILLS;
                step = SCENE_WAIT;
            }
            break;

        case SCENE_WAIT:
            if (memory[SCENE1] || memory[SCENE2] || memory[SCENE3]) {
                finish();
                return false;
            }
            break;

        default:
            break;
    }
    return true;
}
