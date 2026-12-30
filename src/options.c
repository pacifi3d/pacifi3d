/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * options.c
 *
 * What can be given on the command line
 */

#include "options.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cutscene.h"
#include "rom.h"

#define HELP                                                         \
    "Usage: pacifi3d [options] [game]\n"                             \
    "\n"                                                             \
    "Plays Pac-Man in 3D, using your own copy of the arcade ROMs.\n" \
    "\n"                                                             \
    "The game is " DEFAULT_GAME                                      \
    " unless you choose another of these:\n"                         \
    "  " GAMES_1                                                     \
    "\n"                                                             \
    "  " GAMES_2                                                     \
    "\n"                                                             \
    "\n"                                                             \
    "Options:\n"                                                     \
    "  --cutscene N   go straight to cutscene 1, 2 or 3\n"           \
    "  -h, --help     show this help\n"                              \
    "  -V, --version  show the version\n"

/* On Windows there is nowhere to print to, unless started from somewhere that
 * reads what we print */
static void show(const char *text, bool mistake) {
#ifdef _WIN32
    if (_fileno(mistake ? stderr : stdout) < 0) {
        SDL_ShowSimpleMessageBox(mistake ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION,
                                 "Pacifi3D", text, NULL);
        return;
    }
#endif
    fputs(text, mistake ? stderr : stdout);
}

static void mistake(const char *problem, const char *option) {
    char message[512];

    snprintf(message, sizeof(message), "%s%s\nUse --help to see what can be given.\n", problem,
             option);
    show(message, true);
    exit(1);
}

const char *options_read(int argc, char *argv[]) {
    static const char cutscene[] = "--cutscene";
    const size_t length = sizeof(cutscene) - 1;
    const char *game = NULL;
    int i;

    for (i = 1; i < argc; i++) {
        const char *option = argv[i];

        if (!strcmp(option, "-h") || !strcmp(option, "--help") || !strcmp(option, "/?")) {
            show(HELP, false);
            exit(0);
        } else if (!strcmp(option, "-V") || !strcmp(option, "--version")) {
            show("Pacifi3D " PACIFI3D_VERSION "\n", false);
            exit(0);
        } else if (!strncmp(option, cutscene, length) &&
                   (option[length] == 0 || option[length] == '=')) {
            /* the number can follow = or be on its own */
            const char *scene = option[length] == '=' ? option + length + 1
                                : i + 1 < argc        ? argv[++i]
                                                      : "";

            if (!cutscene_choose(scene)) mistake("The cutscene must be 1, 2 or 3", "");
        } else if (option[0] == '-') {
            mistake("Unknown option ", option);
        } else if (game != NULL) {
            mistake("Only one game can be played, so not also ", option);
        } else {
            game = option;
        }
    }
    return game != NULL ? game : DEFAULT_GAME;
}
