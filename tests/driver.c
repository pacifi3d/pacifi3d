/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * driver.c
 *
 * Loaded into the game by run.py, in front of SDL. It takes the place of the
 * functions which wait and which show each frame, so that it can press keys,
 * keep pictures and look at the game's memory, without a player or a window.
 *
 * Only for tests. Unlike the game's own drawing, this may use the memory of
 * Pac-Man itself.
 */

#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* in the game */
extern Uint8 memory[0x10000];
extern int display_mode;
extern void input_direction(int bearing);

#define MAINSTATE 0x4e00
#define LEVELSTATE 0x4e04
#define SCENES 0x4e06 /* one for each, 0 if not playing */
#define LEVEL 0x4e13
#define LIVES 0x4e14
#define CREDITS 0x4e6e
#define LIVESGIVEN 0x4e6f
#define BONUS 0x4e71
#define DIFFICULTY 0x4e73
#define SCORE 0x4e80 /* two digits in each byte, lowest first */

enum { STARTING, DEMO, COININ, PLAYING };
#define MOVING 3 /* level state while Pac-Man can move */

/* memory is tested on starting, so wait for it to settle */
#define SETTLED 90
/* two minutes of the game's time */
#define MAXFRAMES 7200

static enum { WATCH, PLAY, SWITCHES, CUTSCENE } test;
static FILE *pictures;
static int gl_errors = 0;

static void key(SDL_Scancode code, bool down) {
    SDL_Event event;

    SDL_zero(event);
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = code;
    event.key.down = down;
    SDL_PushEvent(&event);
}

/* leave as a player would, so that shutting down is tested too */
static void finish(void) {
    SDL_Event event;

    printf("TEST gl_errors=%d\n", gl_errors);
    fflush(stdout);
    if (pictures != NULL) fclose(pictures);
    pictures = NULL;
    SDL_zero(event);
    event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&event);
}

/*---------------------------------------------------------------------------*/
/* pictures */

/* whether a number is in a list like "300,900" */
static bool listed(const char *list, int number) {
    char *end;

    while (list != NULL && *list != 0) {
        if (strtol(list, &end, 10) == number) return true;
        if (*end != ',') break;
        list = end + 1;
    }
    return false;
}

/* Whether to use the view that was asked for. It takes a while to turn, but
 * drawing every frame in 3D would be slow. */
static bool picture_soon(const char *list, int frame) {
    int i;

    for (i = 0; i <= 60; i++) {
        if (listed(list, frame + i)) return true;
    }
    return false;
}

static int last_listed(const char *list) {
    const char *last = strrchr(list, ',');

    return atoi(last != NULL ? last + 1 : list);
}

static void keep_picture(SDL_Window *window, int frame) {
    static void (*read_pixels)(int, int, int, int, unsigned, unsigned, void *);
    Sint32 header[3];
    Uint8 *pixels;
    int w, h;

    if (read_pixels == NULL) {
        read_pixels = (void (*)(int, int, int, int, unsigned, unsigned,
                                void *))SDL_GL_GetProcAddress("glReadPixels");
    }
    SDL_GetWindowSizeInPixels(window, &w, &h);
    pixels = malloc((size_t)w * h * 4);
    if (pixels == NULL) exit(1);
    read_pixels(0, 0, w, h, 0x1908 /* RGBA */, 0x1401 /* bytes */, pixels);
    header[0] = frame;
    header[1] = w;
    header[2] = h;
    fwrite(header, sizeof(header), 1, pictures);
    fwrite(pixels, 4, (size_t)w * h, pictures);
    free(pixels);
}

/*---------------------------------------------------------------------------*/
/* a player who goes to the nearest dot, away from the ghosts */

#define COLUMNS 28
#define ROWS 36

static int tile_at(int column, int row) {
    return memory[0x4000 + 32 * (COLUMNS + 1 - column) + row - 2];
}

static bool is_dot(int column, int row) {
    int tile = tile_at(column, row);
    return tile >= 0x10 && tile <= 0x16;
}

static bool can_enter(int column, int row) {
    int tile;

    if (row < 3 || row > 33 || column < 0 || column >= COLUMNS) return false;
    tile = tile_at(column, row);
    return tile == 0x40 || is_dot(column, row) || (tile >= 0x90 && tile < 0xb0);
}

static void play(void) {
    static const SDL_Scancode codes[4] = {SDL_SCANCODE_UP, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN,
                                          SDL_SCANCODE_RIGHT};
    static const int dx[4] = {0, -1, 0, 1}, dy[4] = {-1, 0, 1, 0};
    static const int keep_away[3] = {6, 3, 0}; /* braver if there's no way */
    static int held = -1;
    int px = -1, py = -1, gx[8], gy[8], ghosts = 0;
    int i, j, attempt, best = -1;

    for (i = 0; i < 8; i++) {
        int sprite = memory[0x4ff0 + 2 * i] >> 2;
        int color = memory[0x4ff1 + 2 * i] & 0x1f;
        int x = (224 + 15 - memory[0x5060 + 2 * i] + 8) >> 3;
        int y = (272 - memory[0x5061 + 2 * i] + 8) >> 3;

        if (sprite < 8) continue; /* fruit, one has the color of Pac-Man */
        if (color == 9) {
            px = x;
            py = y;
        } else if (color == 1 || color == 3 || color == 5 || color == 7) {
            gx[ghosts] = x;
            gy[ghosts++] = y;
        }
    }
    if (px < 0 || px >= COLUMNS || py < 0 || py >= ROWS) return;

    for (attempt = 0; attempt < 3 && best < 0; attempt++) {
        struct {
            int x, y, first;
        } queue[COLUMNS * ROWS];
        bool seen[ROWS][COLUMNS] = {{false}};
        int head = 0, tail = 1;

        queue[0].x = px;
        queue[0].y = py;
        queue[0].first = -1;
        seen[py][px] = true;
        while (head < tail && best < 0) {
            int x = queue[head].x, y = queue[head].y, first = queue[head].first;

            head++;
            if (first >= 0 && is_dot(x, y)) best = first;
            for (i = 0; i < 4 && best < 0; i++) {
                int nx = x + dx[i], ny = y + dy[i];
                bool safe = true;

                if (!can_enter(nx, ny) || seen[ny][nx]) continue;
                for (j = 0; j < ghosts; j++) {
                    if (abs(gx[j] - nx) + abs(gy[j] - ny) < keep_away[attempt]) safe = false;
                }
                if (!safe) continue;
                seen[ny][nx] = true;
                queue[tail].x = nx;
                queue[tail].y = ny;
                queue[tail++].first = first < 0 ? i : first;
            }
        }
    }

    if (best >= 0 && best != held) {
        if (held >= 0) key(codes[held], false);
        key(codes[best], true);
        held = best;
    }
}

/*---------------------------------------------------------------------------*/

/* Waits for the demo, puts in two coins and starts. Two are enough whatever
 * the switches say. Returns the frames since play began, or 0 before then. */
static int start_game(int *credits) {
    static enum { SETTLE, COINS, START, STARTED } step = SETTLE;
    static int frames = 0;
    int state = memory[MAINSTATE];

    frames++;
    switch (step) {
        case SETTLE:
            /* there is no demo with free play */
            if ((state != DEMO && state != COININ) || memory[LIVESGIVEN] == 0) frames = 0;
            if (frames >= SETTLED) {
                credits[0] = memory[CREDITS];
                step = COINS;
                frames = 0;
            }
            break;

        case COINS:
            if (frames == 1 || frames == 31) key(SDL_SCANCODE_5, true);
            if (frames == 11 || frames == 41) key(SDL_SCANCODE_5, false);
            if (frames == 30) credits[1] = memory[CREDITS];
            if (frames == 60) {
                credits[2] = memory[CREDITS];
                key(SDL_SCANCODE_1, true);
                step = START;
                frames = 0;
            }
            break;

        case START:
            if (frames == 15) key(SDL_SCANCODE_1, false);
            if (state == PLAYING) {
                step = STARTED;
                frames = 0;
            }
            break;

        case STARTED:
            return frames;
    }
    return 0;
}

/* The switches as the game understood them, and what became of the lives when
 * passing 10,000 */
static void test_switches(int frame, const int *credits) {
    static int moving = 0, lives;

    if (frame == 0) return;
    if (memory[LEVELSTATE] == MOVING) moving++;
    if (moving == 20) {
        lives = memory[LIVES];
        memory[SCORE] = 0x80; /* 9,980 */
        memory[SCORE + 1] = 0x99;
        memory[SCORE + 2] = 0;
        moving++;
    }
    if (moving == 200) {
        printf("TEST credits=%d,%d,%d\n", credits[0], credits[1], credits[2]);
        printf("TEST lives=%d\n", lives);
        printf("TEST bonus=%02x\n", memory[BONUS]);
        printf("TEST difficulty=%02x%02x\n", memory[DIFFICULTY + 1], memory[DIFFICULTY]);
        printf("TEST passed_10000=%d\n", memory[SCORE + 2] == 1);
        printf("TEST lives_after=%d\n", memory[LIVES]);
        finish();
        moving++;
    }
}

static void test_cutscene(void) {
    static int scene = 0, frames = 0;
    int i;

    if (frames < 0) return;
    for (i = 0; i < 3 && scene == 0; i++) {
        if (memory[MAINSTATE] == PLAYING && memory[SCENES + i]) scene = i + 1;
    }
    if (scene != 0 && ++frames > 100 && memory[LEVELSTATE] == MOVING) {
        printf("TEST scene=%d\nTEST level=%d\n", scene, memory[LEVEL]);
        finish();
        frames = -1;
    }
}

/*---------------------------------------------------------------------------*/
/* in place of SDL's */

SDL_DECLSPEC void SDLCALL SDL_DelayNS(Uint64 ns) {}

SDL_DECLSPEC SDL_Window *SDLCALL SDL_CreateWindow(const char *title, int w, int h,
                                                  SDL_WindowFlags flags) {
    SDL_Window *(*real)(const char *, int, int, SDL_WindowFlags);
    const char *size = getenv("TEST_SIZE");

    real = (SDL_Window * (*)(const char *, int, int, SDL_WindowFlags))
        dlsym(RTLD_NEXT, "SDL_CreateWindow");
    if (size != NULL) sscanf(size, "%dx%d", &w, &h);
    return real(title, w, h, flags);
}

SDL_DECLSPEC bool SDLCALL SDL_GL_SwapWindow(SDL_Window *window) {
    static bool (*real)(SDL_Window *);
    static unsigned (*get_error)(void);
    static const char *at, *view, *level;
    static int frames = 0, credits[3];
    static bool done = false;
    int frame;

    if (real == NULL) {
        const char *name = getenv("TEST");
        const char *file = getenv("TEST_PICTURES");

        real = (bool (*)(SDL_Window *))dlsym(RTLD_NEXT, "SDL_GL_SwapWindow");
        get_error = (unsigned (*)(void))SDL_GL_GetProcAddress("glGetError");
        if (name != NULL && !strcmp(name, "play")) test = PLAY;
        if (name != NULL && !strcmp(name, "switches")) test = SWITCHES;
        if (name != NULL && !strcmp(name, "cutscene")) test = CUTSCENE;
        at = getenv("TEST_AT");
        view = getenv("TEST_VIEW");
        level = getenv("TEST_LEVEL");
        if (file != NULL) pictures = fopen(file, "wb");
    }
    while (get_error() != 0) gl_errors++;

    /* pictures are numbered from when play begins, if there is a player */
    frame = ++frames;
    if (test == PLAY || test == SWITCHES) frame = start_game(credits);
    if (view != NULL) display_mode = at == NULL || picture_soon(at, frame) ? atoi(view) : 0;
    /* only changes the fruit, as the speed was chosen when the game began */
    if (level != NULL && frame > 0) memory[LEVEL] = atoi(level) - 1;
    if (test == PLAY && frame > 0) {
        input_direction(0); /* the player looks at the maze from above */
        play();
    }
    if (test == SWITCHES) test_switches(frame, credits);
    if (test == CUTSCENE) test_cutscene();

    if (pictures != NULL && at != NULL && frame > 0) {
        if (listed(at, frame)) keep_picture(window, frame);
        if (frame >= last_listed(at)) {
            finish();
            done = true;
        }
    }
    if (!done && frames == MAXFRAMES) {
        printf("TEST gave_up=state %d/%d\n", memory[MAINSTATE], memory[LEVELSTATE]);
        finish();
    }
    return real(window);
}
