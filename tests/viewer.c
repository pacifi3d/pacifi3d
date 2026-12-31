/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * viewer.c
 *
 * Shows any tile or sprite, both as the original picture and in 3D, to look at
 * from every side. The game's own code loads the ROMs and does the drawing, and
 * this takes the place of pacifi3d.c.
 */

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "matrix.h"
#include "pacifi3d.h"
#include "render.h"
#include "rom.h"
#include "settings.h"
#include "video.h"
#include "video3d.h"

/* panels on the left and right, in their own pixels. The window starts this high */
#define PANELW 300
#define PANELH 700
#define WINDOWW 1200

/* the sheet of every picture, in the right panel */
#define SHEETX 22
#define SHEETY 50
#define SHEETSIZE 256

#define COLORS 32
#define MAXZOOM 3.0
#define MINZOOM 0.2

static bool showing_sprites = true;
static int numbers[2] = {0, 0};         /* the tile and the sprite */
static int chosen_colors[2] = {-1, -1}; /* -1 for the usual one */
static int style = STYLE_SHADED;
static double tilt, turn, zoom, move_x, move_y;
static bool moving = false; /* whether fruit turn */

static int window_w = WINDOWW, window_h = PANELH; /* in pixels */
static SDL_Surface *panel;
static SDL_Renderer *writer; /* draws on the panel */

/*---------------------------------------------------------------------------*/
/* what the game expects of pacifi3d.c. The Z80 never runs. */

void fatal_error(const char *format, ...) {
    va_list arguments;

    va_start(arguments, format);
    fprintf(stderr, "Error: ");
    vfprintf(stderr, format, arguments);
    fprintf(stderr, "\n");
    va_end(arguments);
    exit(1);
}

void pacman_reset(void) {}
void pacman_shutdown(void) {}
void pacman_quit(void) {}
void set_interrupt_vector(int vector) {}
double amount_frame_complete(void) { return 0.0; }

/*---------------------------------------------------------------------------*/
/* what there is to see */

/* these are the same as in the game, which was watched to find them */
static const int fruit_colors[FRUITS] = {20, 15, 21, 22, 20, 23, 9, 22};

typedef struct {
    int first, last;
    int color;
    const char *name;
} group;

static const group sprite_groups[] = {
    {0, 0, 20, "Cherry"},
    {1, 1, 15, "Strawberry"},
    {2, 2, 21, "Orange"},
    {3, 3, 22, "Bell"},
    {4, 4, 20, "Apple"},
    {5, 5, 23, "Melon"},
    {6, 6, 9, "Galaxian"},
    {7, 7, 22, "Key"},
    {8, 9, 1, "Patched ghost"},
    {10, 11, 30, "Bare ghost"},
    {12, 13, 1, "Dragged sheet"},
    {16, 27, 22, "Part of giant Pac-Man"},
    {28, 29, 17, "Scared ghost"},
    {30, 31, 0, "Blank"},
    {32, 33, 1, "Ghost, right"},
    {34, 35, 1, "Ghost, down"},
    {36, 37, 1, "Ghost, left"},
    {38, 39, 1, "Ghost, up"},
    {40, 43, 24, "Points for a ghost"},
    {44, 48, 9, "Pac-Man"},
    {50, 51, 29, "Torn ghost"},
    {52, 62, 9, "Pac-Man dying"},
    {0, 63, 9, ""},
};

static const group tile_groups[] = {
    {16, 16, 16, "Pill"},
    {20, 20, 16, "Power pill"},
    {32, 35, 9, "Spare Pac-Man"},
    {48, 57, 15, "Number"},
    {64, 64, 16, "Blank"},
    {65, 90, 15, "Letter"},
    {93, 95, 31, "PTS"},
    {96, 109, 1, "Nail and torn cloth"},
    {128, 143, 3, "Points for fruit"},
    {144, 175, -1, "Part of a fruit"},
    {176, 181, 1, "Part of a ghost"},
    {206, 207, 24, "Gate"},
    {208, 251, 16, "Wall"},
    {0, 63, 15, ""},
    {0, 255, 16, ""},
};

static const group *current_group(void) {
    const group *g = showing_sprites ? sprite_groups : tile_groups;
    int number = numbers[showing_sprites];

    /* the last has everything */
    while (number < g->first || number > g->last) g++;
    return g;
}

static int current_color(void) {
    const group *g = current_group();

    if (chosen_colors[showing_sprites] != -1) return chosen_colors[showing_sprites];
    if (g->color == -1) return fruit_colors[(numbers[0] - g->first) / 4];
    return g->color;
}

static int count(void) { return showing_sprites ? 64 : 256; }
static int picture_size(void) { return showing_sprites ? 16 : 8; }

static void choose(int number) {
    numbers[showing_sprites] = (number + count()) % count();
    chosen_colors[showing_sprites] = -1;
}

/* colors which are all black, as many are, can't be seen */
static void choose_color(int step) {
    int color = current_color(), i;

    for (i = 0; i < COLORS; i++) {
        color = (color + step + COLORS) % COLORS;
        if (colortable[4 * color + 1] || colortable[4 * color + 2] || colortable[4 * color + 3]) {
            break;
        }
    }
    chosen_colors[showing_sprites] = color;
}

static void reset_view(void) {
    tilt = -50.0;
    turn = 0.0;
    zoom = 1.0;
    move_x = move_y = 0.0;
    fruit_turn = 0.0;
}

/*---------------------------------------------------------------------------*/
/* drawing */

/* The model is this far from the viewer, who is at 2.5. Large and far away is
 * less distorted than small and near. */
#define AWAY 10.0

static void draw_model(void) {
    int number = numbers[showing_sprites], color = 4 * current_color();
    double size = 2.0 * AWAY * tan(SDL_PI_D / 6.0); /* the height that is seen */
    double kept = fruit_turn;
    double scale = 0.5 * size * zoom / picture_size();

    matrix_identity();
    matrix_translate(move_x * size, move_y * size, 2.5 - AWAY);
    matrix_rotate(tilt, 1.0, 0.0, 0.0);
    matrix_rotate(turn, 0.0, 0.0, 1.0);
    render_sun(-0.4, 0.5, 0.8);
    render_lamps_off();
    matrix_scale(scale, scale, scale);

    if (!showing_sprites) {
        render_material(tile_material(number));
        draw_3d_tile(number, color);
        return;
    }
    if (IS_BIG_PACMAN(number)) {
        /* it's drawn whole, so put its middle here */
        double x, y;

        big_pacman_middle(number, &x, &y);
        matrix_scale(0.5, 0.5, 0.5);
        matrix_translate(-x, -y, -RADIUS);
    }
    render_material(MATERIAL_SPRITE);
    draw_3d_sprite(number, color);
    if (!moving) fruit_turn = kept;
}

static void write_text(double x, double y, double size, const char *format, ...) {
    char text[80];
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    SDL_SetRenderScale(writer, size, size);
    SDL_SetRenderDrawColor(writer, 200, 200, 200, 255);
    SDL_RenderDebugText(writer, x / size, y / size, text);
    SDL_SetRenderScale(writer, 1.0, 1.0);
}

static void fill(double x, double y, double w, double h, int r, int g, int b) {
    SDL_FRect area;

    area.x = x;
    area.y = y;
    area.w = w;
    area.h = h;
    SDL_SetRenderDrawColor(writer, r, g, b, 255);
    SDL_RenderFillRect(writer, &area);
}

static void fill_color(double x, double y, double w, double h, int color) {
    const double *rgb = glcolors[color];

    fill(x, y, w, h, 255.0 * rgb[0] + 0.5, 255.0 * rgb[1] + 0.5, 255.0 * rgb[2] + 0.5);
}

/* pictures are stored from the bottom right */
static void draw_flat(int number, int color, double left, double top, double pixel) {
    int size = picture_size(), x, y;

    for (y = 0; y < size; y++) {
        for (x = 0; x < size; x++) {
            int up = size - 1 - y, column = size - 1 - x;
            int value = showing_sprites ? sprites[number][up][column] : tiles[number][up][column];

            if (colortable[4 * color + value] == 0) continue;
            fill_color(left + x * pixel, top + y * pixel, pixel, pixel, 4 * color + value);
        }
    }
}

static void clear_panel(void) {
    SDL_SetRenderDrawColor(writer, 24, 24, 28, 255);
    SDL_RenderClear(writer);
}

/* at the left or right edge of the window, nearer than any model */
static void show_panel(bool right) {
    double z = 1.4;
    double top = (2.5 - z) * tan(SDL_PI_D / 6.0);
    double width = 2.0 * top * PANELW / PANELH;
    double edge = top * window_w / window_h;

    SDL_RenderPresent(writer);
    matrix_identity();
    matrix_translate(right ? edge - width : -edge, top, z);
    render_picture(panel->pixels, PANELW, PANELH, width, 2.0 * top);
}

/* the original picture, and what is known about it */
static void draw_left_panel(void) {
    int number = numbers[showing_sprites], color = current_color(), i;

    clear_panel();
    write_text(22, 22, 2, "%s %d", showing_sprites ? "Sprite" : "Tile", number);
    write_text(22, 50, 1, "%s", current_group()->name);

    fill(22, 72, 256, 256, 0, 0, 0);
    draw_flat(number, color, 22, 72, 256.0 / picture_size());

    write_text(22, 350, 2, "Color %d", color);
    for (i = 0; i < 4; i++) {
        int entry = 4 * color + i;

        fill(22 + 66 * i, 376, 58, 40, 90, 90, 90);
        fill_color(23 + 66 * i, 377, 56, 38, entry);
        write_text(22 + 66 * i, 422, 1, "%d", i);
        write_text(22 + 66 * i, 434, 1, "%02x%02x%02x", (int)(255.0 * glcolors[entry][0] + 0.5),
                   (int)(255.0 * glcolors[entry][1] + 0.5),
                   (int)(255.0 * glcolors[entry][2] + 0.5));
    }
    write_text(22, 470, 1, "Lighting  %s", style_names[style]);
    write_text(22, 486, 1, "Tilt      %.0f", tilt);
    write_text(22, 502, 1, "Turn      %.0f", turn);
    write_text(22, 518, 1, "Zoom      %.2f", zoom);
}

/* all of the pictures to choose from, and the keys */
static void draw_right_panel(void) {
    static const char *const help[] = {
        "Drag             turn and tilt",  "Right drag       move",
        "Wheel, + -       zoom",           "Click above      choose",
        "Arrows           choose",         "Tab              tiles or sprites",
        "[ ]              color",          "Backspace        usual color",
        "Space            fruit turns",    "T F B            top, front, back",
        "R                reset the view", "F4               lighting",
        "F12              save a picture", "Escape           quit",
    };
    int across = SHEETSIZE / (2 * picture_size());
    int cell = SHEETSIZE / across, number = numbers[showing_sprites], i;

    int row = number / across, column = number % across;
    int down = count() / across;

    clear_panel();
    write_text(22, 22, 2, "%s", showing_sprites ? "Sprites" : "Tiles");
    fill(SHEETX, SHEETY, SHEETSIZE, down * cell, 0, 0, 0);
    fill(SHEETX - 2 + column * cell, SHEETY - 2 + row * cell, cell + 4, cell + 4, 255, 255, 255);
    fill(SHEETX + column * cell, SHEETY + row * cell, cell, cell, 70, 70, 90);
    {
        /* each in its usual color */
        int kept = chosen_colors[showing_sprites];

        for (i = 0; i < count(); i++) {
            numbers[showing_sprites] = i;
            chosen_colors[showing_sprites] = i == number ? kept : -1;
            draw_flat(i, current_color(), SHEETX + i % across * cell, SHEETY + i / across * cell,
                      2);
        }
        numbers[showing_sprites] = number;
        chosen_colors[showing_sprites] = kept;
    }
    for (i = 0; i < (int)SDL_arraysize(help); i++) write_text(22, 340 + 18 * i, 1, "%s", help[i]);
}

static void draw(void) {
    render_begin(style);
    draw_model();
    render_finish(1.0, 1.0);
    draw_left_panel();
    show_panel(false);
    draw_right_panel();
    show_panel(true);
}

/*---------------------------------------------------------------------------*/
/* the mouse and keys */

static void resized(void) {
    int w, h;

    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w <= 0 || h <= 0) return;
    window_w = w;
    window_h = h;
    video_resize(w, h);
}

/* choose from the sheet. Returns false if the mouse isn't over it */
static bool click(double mouse_x, double mouse_y) {
    int w, h, across = SHEETSIZE / (2 * picture_size());
    double scale, x, y;

    SDL_GetWindowSize(window, &w, &h);
    scale = (double)PANELH / h;
    x = (mouse_x - w) * scale + PANELW - SHEETX;
    y = mouse_y * scale - SHEETY;
    if (x < 0.0 || y < 0.0 || x >= SHEETSIZE || y >= SHEETSIZE) return false;
    choose((int)(y * across / SHEETSIZE) * across + (int)(x * across / SHEETSIZE));
    return true;
}

static void change_zoom(double times) { zoom = SDL_clamp(zoom * times, MINZOOM, MAXZOOM); }

static void look(double new_tilt, double new_turn) {
    tilt = new_tilt;
    turn = new_turn;
}

/* returns false to quit */
static bool key(SDL_Keycode code) {
    int across = SHEETSIZE / (2 * picture_size()), number = numbers[showing_sprites];

    switch (code) {
        case SDLK_ESCAPE:
            return false;
        case SDLK_LEFT:
            choose(number - 1);
            break;
        case SDLK_RIGHT:
            choose(number + 1);
            break;
        case SDLK_UP:
            choose(number - across);
            break;
        case SDLK_DOWN:
            choose(number + across);
            break;
        case SDLK_TAB:
            showing_sprites = !showing_sprites;
            break;
        case SDLK_LEFTBRACKET:
            choose_color(-1);
            break;
        case SDLK_RIGHTBRACKET:
            choose_color(1);
            break;
        case SDLK_BACKSPACE:
            chosen_colors[showing_sprites] = -1;
            break;
        case SDLK_EQUALS:
        case SDLK_PLUS:
        case SDLK_KP_PLUS:
            change_zoom(1.1);
            break;
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            change_zoom(1.0 / 1.1);
            break;
        case SDLK_SPACE:
            moving = !moving;
            break;
        case SDLK_T:
            look(0.0, 0.0);
            break;
        case SDLK_F:
            look(-90.0, 0.0);
            break;
        case SDLK_B:
            look(-90.0, 180.0);
            break;
        case SDLK_R:
            reset_view();
            break;
        case SDLK_F4:
            style = (style + 1) % MAX_STYLES;
            break;
        case SDLK_F12:
            draw(); /* what was shown may be gone */
            video_save_snapshot();
            break;
        default:
            break;
    }
    return true;
}

/* returns false to quit */
static bool handle(const SDL_Event *event) {
    static bool dragging = false;
    int w, h;

    switch (event->type) {
        case SDL_EVENT_QUIT:
            return false;
        case SDL_EVENT_KEY_DOWN:
            return key(event->key.key);
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            resized();
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            change_zoom(pow(1.1, event->wheel.y));
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            dragging =
                event->button.button != SDL_BUTTON_LEFT || !click(event->button.x, event->button.y);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (!dragging) break;
            if (event->motion.state & SDL_BUTTON_LMASK) {
                turn = remainder(turn + event->motion.xrel / 2.0, 360.0);
                tilt = SDL_clamp(tilt + event->motion.yrel / 2.0, -180.0, 180.0);
            } else if (event->motion.state & (SDL_BUTTON_RMASK | SDL_BUTTON_MMASK)) {
                SDL_GetWindowSize(window, &w, &h);
                move_x += event->motion.xrel / h;
                move_y -= event->motion.yrel / h;
            }
            break;
        default:
            break;
    }
    return true;
}

/*---------------------------------------------------------------------------*/

static void usage(void) {
    puts(
        "Usage: viewer [options] [game]\n"
        "  --tile NUMBER     start with this tile, 0 to 255\n"
        "  --sprite NUMBER   or this sprite, 0 to 63\n"
        "  --color NUMBER    0 to 31, instead of the usual one\n"
        "  --style NAME      shaded, shiny, night, neon or flat\n"
        "  --tilt DEGREES    0 from above, -90 from the front\n"
        "  --turn DEGREES\n"
        "  --zoom TIMES      0.2 to 3\n"
        "  --snap            save a picture as F12 does, and quit");
    exit(1);
}

static double number_within(const char *text, double low, double high) {
    char *end;
    double number = text != NULL ? strtod(text, &end) : 0.0;

    if (text == NULL || end == text || *end != 0 || !(number >= low && number <= high)) usage();
    return number;
}

int main(int argc, char *argv[]) {
    const char *game = DEFAULT_GAME;
    bool snap = false, running = true;
    int i;

    reset_view();
    for (i = 1; i < argc; i++) {
        const char *value = argv[i + 1]; /* NULL after the last */

        if (!strcmp(argv[i], "--snap")) {
            snap = true;
        } else if (argv[i][0] != '-') {
            game = argv[i];
        } else {
            if (!strcmp(argv[i], "--tile")) {
                numbers[0] = number_within(value, 0, 255);
                showing_sprites = false;
            } else if (!strcmp(argv[i], "--sprite")) {
                numbers[1] = number_within(value, 0, 63);
                showing_sprites = true;
            } else if (!strcmp(argv[i], "--color")) {
                chosen_colors[0] = chosen_colors[1] = number_within(value, 0, COLORS - 1);
            } else if (!strcmp(argv[i], "--tilt")) {
                tilt = number_within(value, -180, 180);
            } else if (!strcmp(argv[i], "--turn")) {
                turn = number_within(value, -360, 360);
            } else if (!strcmp(argv[i], "--zoom")) {
                zoom = number_within(value, MINZOOM, MAXZOOM);
            } else if (!strcmp(argv[i], "--style") && value != NULL) {
                for (style = 0; style < MAX_STYLES; style++) {
                    if (!strcmp(value, style_names[style])) break;
                }
                if (style == MAX_STYLES) usage();
            } else {
                usage();
            }
            i++;
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) fatal_error("Could not start SDL: %s", SDL_GetError());
    load_game(game);
    video_init(WINDOWW, PANELH);

    /* the game's settings may have made it fullscreen. They are never saved here */
    SDL_SetWindowFullscreen(window, false);
    SDL_SetWindowTitle(window, "Pacifi3D tile and sprite viewer");
    SDL_SyncWindow(window);
    resized();
    SDL_GL_SetSwapInterval(1);

    panel = SDL_CreateSurface(PANELW, PANELH, SDL_PIXELFORMAT_RGBX32);
    writer = panel != NULL ? SDL_CreateSoftwareRenderer(panel) : NULL;
    if (writer == NULL) fatal_error("Could not make the panels: %s", SDL_GetError());

    if (snap) {
        draw();
        video_save_snapshot();
        running = false;
    }
    while (running) {
        SDL_Event event;

        while (running && SDL_PollEvent(&event)) running = handle(&event);
        draw();
        SDL_GL_SwapWindow(window);
        SDL_Delay(10); /* in case the display doesn't make us wait */
    }

    SDL_DestroyRenderer(writer);
    SDL_DestroySurface(panel);
    render_shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
