/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * choose.c
 *
 * Android apps can't look through the phone's files, so the player chooses the
 * ROMs. They are copied to the app's own folder, which no other app can see.
 */

#include "choose.h"

#include "pacifi3d.h"

#define MAXFILES 16
#define MAXSIZE (16 * 1024 * 1024) /* these are much smaller */

#define FIRST_TIME                                                                       \
    "Pacifi3D plays the original arcade game, which isn't included. "                    \
    "Choose your own copy of its ROMs, such as puckman.zip.\n\n"                         \
    "To play, tap to insert a coin, and tap again to start. Steer with the joystick. A " \
    "gamepad works too."
#define NOT_ENOUGH                                                             \
    "Those files don't have all the ROMs of a game that Pacifi3D knows.\n\n"   \
    "It can play these: " GAMES_1 " " GAMES_2                                  \
    ".\n\n"                                                                    \
    "Some of them also need puckman.zip. Press and hold to choose more files " \
    "than one."
#define NO_CHOOSER "Android could not show your files.\n\n%s"

/* Opens the page with the licenses, see AndroidManifest.xml. It starts with the
 * app's ID, as the one for testing can be on the same phone */
#ifdef PACIFI3D_TEST_APP
#define LICENSES_PAGE "io.github.pacifi3d.debug:licenses"
#else
#define LICENSES_PAGE "io.github.pacifi3d:licenses"
#endif

/* Android calls chosen() from another thread */
static char *files[MAXFILES];
static int file_count;
static char problem[256];
static SDL_AtomicInt chooser_done;

static void SDLCALL chosen(void *unused, const char *const *list, int filter) {
    file_count = 0;
    SDL_strlcpy(problem, list == NULL ? SDL_GetError() : "", sizeof(problem));
    while (list != NULL && list[file_count] != NULL && file_count < MAXFILES) {
        files[file_count] = SDL_strdup(list[file_count]);
        file_count++;
    }
    SDL_SetAtomicInt(&chooser_done, 1);
}

enum { QUIT, LICENSES, CHOOSE };

/* false to quit */
static bool ask(const char *message) {
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, QUIT, "Quit"},
        {0, LICENSES, "Licenses"},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, CHOOSE, "Choose"},
    };
    const SDL_MessageBoxData box = {SDL_MESSAGEBOX_INFORMATION, NULL,    "Pacifi3D", message,
                                    SDL_arraysize(buttons),     buttons, NULL};
    int button;

    do {
        button = QUIT;
        if (!SDL_ShowMessageBox(&box, &button)) return false;
        /* the question is there again on coming back */
        if (button == LICENSES) SDL_OpenURL(LICENSES_PAGE);
    } while (button == LICENSES);
    return button == CHOOSE;
}

/* false if the app is to close */
static bool show_chooser(void) {
    static const SDL_DialogFileFilter zips = {"ROMs", "zip"};
    SDL_Event event;

    SDL_SetAtomicInt(&chooser_done, 0);
    SDL_ShowOpenFileDialog(chosen, NULL, NULL, &zips, 1, NULL, true);
    while (!SDL_GetAtomicInt(&chooser_done)) {
        /* the app sleeps in here, as the chooser is in front of it */
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) return false;
        }
        SDL_Delay(10);
    }
    return true;
}

static void rom_path(char *path, size_t size, int number) {
    SDL_snprintf(path, size, "%s/chosen%d.zip", rom_home(), number);
}

static void copy_file(const char *from, const char *to) {
    SDL_IOStream *in = SDL_IOFromFile(from, "rb");
    Sint64 length = in != NULL ? SDL_GetIOSize(in) : -1;
    void *data = NULL;
    size_t got = 0;

    /* something else, and maybe too big to read */
    if (length > MAXSIZE) {
        SDL_Log("%s is too big", from);
        SDL_CloseIO(in);
        return;
    }
    if (in != NULL) data = SDL_LoadFile_IO(in, &got, true);
    if (data == NULL || !SDL_SaveFile(to, data, got)) {
        SDL_Log("Could not copy %s: %s", from, SDL_GetError());
    }
    SDL_free(data);
}

/* replaces what was chosen before */
static void keep_files(void) {
    char path[1024];
    int i;

    for (i = 0; i < MAXFILES; i++) {
        rom_path(path, sizeof(path), i);
        SDL_RemovePath(path);
        if (i < file_count) {
            copy_file(files[i], path);
            SDL_free(files[i]);
        }
    }
    file_count = 0;
}

bool android_load_game(void) {
    char message[1024] = FIRST_TIME;

    /* SDL needs this to notice that the app has gone behind the chooser */
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        fatal_error("Could not start video: %s", SDL_GetError());
    }

    while (!load_any_game()) {
        if (!ask(message) || !show_chooser()) return false;

        if (problem[0] != '\0') {
            SDL_snprintf(message, sizeof(message), NO_CHOOSER, problem);
        } else if (file_count > 0) {
            keep_files();
            SDL_strlcpy(message, NOT_ENOUGH, sizeof(message));
        }
    }
    return true;
}
