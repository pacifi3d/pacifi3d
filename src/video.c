/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*******************************************
**** VIDEO.C - Video Hardware Emulation ****
*******************************************/

/*-- Include Files -----------------------------------------------------------*/
#include "video.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pacifi3d.h"
#include "settings.h"
#include "touch.h"
#include "video3d.h"

/*-- Defines -----------------------------------------------------------------*/
/* width = 224, height= 288*/
#define SCREENWIDTH (28 * 8)
#define SCREENHEIGHT (36 * 8)

/* size of the 2D screen when drawn */
#define PICTUREWIDTH 0.5625
#define PICTUREHEIGHT 0.875

#define TOTAL_COLORS 0x80
/* the Galaxian has the same color */
#define PACMAN_COLOR 9
#define IS_PACMAN(sprite, color) ((color) == PACMAN_COLOR && !IS_FRUIT(sprite))

/*-- Global Variables --------------------------------------------------------*/
Uint8 tilerom[0x1000];
Uint8 spriterom[0x1000];
Uint8 prom[0x120];
int colortable[0x80];

/* OpenGL palette*/
double glcolors[0x80][3];
double colors[0x10][3];

Uint32 paldata[0x10];
Uint32 paldata2[0x80];

Uint8 tiles[256][8][8];
Uint8 sprites[64][16][16];

SDL_Window *window;
static SDL_Surface *video_buffer;
static SDL_Surface *tile_layer;

static SDL_Rect screenrect = {0, 0, SCREENWIDTH, SCREENHEIGHT};

int display_mode = THIRD_PERSON;
static int style = STYLE_SHADED;
static bool fullscreen = false;
static double rotx = -50.0; /* tilt and turn of the maze */
static double rotz = -25.0;

/* size of the window in pixels */
static int width = 0;
static int height = 0;

static int magictile = 255;

/*-- Function Prototypes -----------------------------------------------------*/
static void video_palette_init(void);
static void video_tile_init(void);
static void video_sprite_init(void);

/*----------------------------------------------------------------------------*/
static void get_settings(settings *s) {
    s->style = style;
    s->view = display_mode;
    s->fullscreen = fullscreen;
    s->tilt = rotx;
    s->turn = rotz;
    s->joystick_right = touch_stick_right;
    s->arcade = arcade;
}

void video_save_settings(void) {
    settings s;

    get_settings(&s);
    settings_save(&s);
}

static void load_settings(void) {
    settings s;

    get_settings(&s);
    settings_load(&s);
    style = s.style;
    display_mode = s.view;
    fullscreen = s.fullscreen;
    rotx = s.tilt;
    rotz = s.turn;
    touch_stick_right = s.joystick_right;
    arcade = s.arcade;
}

void video_init(int w, int h) {
    SDL_Rect usable;
    double scale;

    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        fatal_error("Could not start video: %s", SDL_GetError());
    }

    load_settings();
#ifdef SDL_PLATFORM_ANDROID
    /* hides the bars at the edges of the screen */
    fullscreen = true;
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
    /* browsers want the player to ask for it each time */
    fullscreen = false;
#endif

    window = render_create_window(
        VERSION1, w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (window == NULL) {
        fatal_error(
            "Pacifi3D needs OpenGL 3.3 or OpenGL ES 3.0, which could not be started. "
            "Updating your graphics driver may help.\n\n%s",
            SDL_GetError());
    }

    /* Where window sizes are in physical pixels, enlarge to suit the display */
    scale = SDL_GetWindowDisplayScale(window) / SDL_GetWindowPixelDensity(window);
    if (scale > 1.0) {
        if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &usable)) {
            scale = SDL_min(scale, 0.9 * usable.w / w);
            scale = SDL_min(scale, 0.9 * usable.h / h);
        }
        if (scale > 1.0) {
            SDL_SetWindowSize(window, w * scale, h * scale);
            SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
    }

#ifndef SDL_PLATFORM_EMSCRIPTEN
    /* We keep our own time, as the display may not run at Pac-Man's speed */
    SDL_GL_SetSwapInterval(0);
#endif

    if (fullscreen) SDL_SetWindowFullscreen(window, true);
    SDL_ShowWindow(window);
    SDL_SyncWindow(window);
    SDL_GetWindowSizeInPixels(window, &w, &h);
    video_resize(w, h);

    /* create 2D pixel buffers for pacman emulation */
    /* bytes are always in R,G,B order, as OpenGL expects */
    video_buffer = SDL_CreateSurface(SCREENWIDTH, SCREENHEIGHT, SDL_PIXELFORMAT_RGBX32);
    tile_layer = SDL_CreateSurface(SCREENWIDTH, SCREENHEIGHT, SDL_PIXELFORMAT_RGBX32);

    if (video_buffer == NULL || tile_layer == NULL) {
        fatal_error("Could not make the 2D screen: %s", SDL_GetError());
    }

    video_palette_init();
    video_tile_init();
    video_sprite_init();

    /* initialise 3d objects */
    init_pacman_3d_objs();
}

void video_resize(int w, int h) {
    /* nothing to draw on, such as when minimised */
    if (w <= 0 || h <= 0) return;

    /* store new width and height */
    width = w;
    height = h;

    render_resize(width, height);
}

/*----------------------------------------------------------------------------*/
void video_shutdown(void) {
    /* in case the maze is being dragged */
    if (window != NULL) video_save_settings();

    SDL_DestroySurface(video_buffer);
    SDL_DestroySurface(tile_layer);
    render_shutdown();
    if (window != NULL) SDL_DestroyWindow(window);
}

/*----------------------------------------------------------------------------*/

static void set_fullscreen(bool on) {
    /* the window's new size arrives as an event */
    if (!SDL_SetWindowFullscreen(window, on)) {
        fprintf(stderr, "Could not change fullscreen: %s\n", SDL_GetError());
        return;
    }
    fullscreen = on;
    video_save_settings();
}

void video_fullscreen_toggle(void) {
    set_fullscreen((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) == 0);
}

void video_leave_fullscreen(void) {
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) set_fullscreen(false);
}

/* the maximize button goes to fullscreen */
void video_maximized(void) {
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) return;

    /* Otherwise leaving fullscreen would go back to a maximized window, and
     * so straight to fullscreen again */
    SDL_RestoreWindow(window);
    SDL_SyncWindow(window);
    set_fullscreen(true);
}

void video_mode_toggle(void) {
    display_mode = (display_mode + 1) % MAX_VIEWS;
    /* reset control direction if returning to non-first person style mode */
    if (display_mode < FIRST_PERSON) {
        input_direction(NORTH);
    }
    video_save_settings();
}

void video_style_toggle(void) {
    char title[64];

    style = (style + 1) % MAX_STYLES;
    snprintf(title, sizeof(title), VERSION1 " - %s", style_names[style]);
    SDL_SetWindowTitle(window, title);
    video_save_settings();
}

/*----------------------------------------------------------------------------*/
/* Each color is made by resistors, which are switched on by bits of the PROM.
 * The lower the resistance the brighter it gets. */
static int brightness(int bits) {
    static const double ohms[3] = {1000.0, 470.0, 220.0};
    double on = 0.0, all = 0.0;
    int i;

    for (i = 0; i < 3; i++) {
        all += 1.0 / ohms[i];
        if (bits & (1 << i)) on += 1.0 / ohms[i];
    }
    return (int)(255.0 * on / all + 0.5);
}

/* The first PROM has 32 colors of which 16 are used, with bits BBGGGRRR. Blue
 * doesn't have the weakest resistor. The second PROM chooses four of those
 * colors for each of the color numbers used by tiles and sprites. */
static void video_palette_init(void) {
    const Uint8 *choices = prom + 0x20;
    int i, j;

    for (i = 0; i < 0x10; i++) {
        int rgb[3];

        rgb[0] = brightness(prom[i] & 7);
        rgb[1] = brightness((prom[i] >> 3) & 7);
        rgb[2] = brightness((prom[i] >> 6) << 1);

        for (j = 0; j < 3; j++) colors[i][j] = rgb[j] / 255.0;
        paldata[i] = SDL_MapSurfaceRGB(video_buffer, rgb[0], rgb[1], rgb[2]);
    }

    for (i = 0; i < TOTAL_COLORS; i++) {
        colortable[i] = choices[i] & 0x0f;
        paldata2[i] = paldata[colortable[i]];
        memcpy(glcolors[i], colors[colortable[i]], sizeof(glcolors[i]));
    }
}

/*---------------------------------------------------------------------------*/
/* tiles */

/* Graphics are stored in strips, 4 pixels high and 8 wide. Each byte has a
 * column of 4 pixels, starting from the right of the strip. The lowest pixel
 * has bit 0 for the first half of its color and bit 4 for the second.
 *
 * They are decoded with rows from the bottom and columns from the right. */
static int strip_pixel(const Uint8 *strip, int up, int column) {
    int bits = strip[column] >> up;

    return (bits & 1) | ((bits >> 3) & 2);
}

/* two strips, with the bottom one first */
static void video_tile_init(void) {
    int tile, up, column;

    for (tile = 0; tile < 256; tile++) {
        for (up = 0; up < 8; up++) {
            const Uint8 *strip = tilerom + 16 * tile + 8 * (up / 4);

            for (column = 0; column < 8; column++) {
                tiles[tile][up][column] = strip_pixel(strip, up % 4, column);
            }
        }
    }
}

static void drawtile(int tile, int color, int x, int y) {
    Uint32 *pixels;
    int i, j;

    color *= 4;

    pixels = (Uint32 *)tile_layer->pixels;
    pixels += (y * SCREENWIDTH) + x;

    for (i = 0; i < 8; i++) {
        for (j = 0; j < 8; j++) {
            pixels[j] = paldata2[color + tiles[tile][7 - i][7 - j]];
        }
        pixels += SCREENWIDTH;
    }
}

void video_inc_tile(void) {
    magictile = (magictile + 1) % 256;
    printf("magictile=%d\n", magictile);
}

void video_dec_tile(void) {
    magictile = (magictile - 1);
    if (magictile == -1) magictile = 255;
    printf("magictile=%d\n", magictile);
}

/* tiles */
/*
    0 = zero
    16 = pill
    20 = power pill

    38 = Quote
    48 - 57 = zero - nine
    64 = transparent
    65 - 90 = A - Z

    93-95 = PTS (title screen)

    96-109 = nail and torn cloth in the second cutscene

    144-175 = fruit, four tiles each: cherry, strawberry, orange, bell,
              apple, melon, Galaxian, key

    176-181 = ghosts on title screen

    206 = gate right
    207 = gate left
    208 = top right corner
    209 = top left corner
    210 = wall right
    211 = wall left
    212 = bottom right corner

    218 = top wall (right side of screen)
    219 = top wall (left side of screen)
    220 = bottom wall (right side of screen)
    221 = bottom wall (left side of screen)

    222 = top of object (right side of screen)
    223 = top of object (left side of screen)

    228 = bottom of object (right side of screen)
    229 = bottom of object (left side of screen)
    230 = top right corner of object
    231 = top left corner of object
    232 = right side of object
    233 = left side of object
    234 = bottom right of object
    235 = botom left of object

*/

static char textlayer[256] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, /* 0-15 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, /* 16-31 */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 32-47 */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 48-63 */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 64-79 */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 80-95 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 96-111 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 112-127 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 128-143 */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 144-159 */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 160-175 */
    1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 176-191 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 192-207 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 208-223 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 224-239 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0  /* 240-255 */
};

/* These are worked out from the video memory at the start of each frame, rather
 * than from the game's own, so that they suit other versions of the game */
static bool maze_shown;
static int view; /* usually display_mode */

static bool big_pacman_done;

static bool is_wall(int tile) {
    return tile != 64 && tile < 252 && !textlayer[tile] && tile != 16 && tile != 20 &&
           !IS_NAIL(tile);
}

/* one wall is enough, as other screens have none */
static bool has_maze(void) {
    int offs;

    for (offs = 0; offs < TILE_PLACES; offs++) {
        if (is_wall(tile_numbers[offs])) return true;
    }
    return false;
}

/* Title screens and cutscenes have no maze. Views from inside it make no sense
 * there, as they would miss most of what happens. */
static void choose_view(void) {
    view = display_mode;

    /* only these need to know, the second for its floor */
    maze_shown = (view >= FIRST_PERSON || style == STYLE_NIGHT) && has_maze();

    if (view >= FIRST_PERSON && !maze_shown) view = THIRD_PERSON;
}

render_material_type tile_material(int tile) {
    if (textlayer[tile]) return MATERIAL_TEXT;
    if (tile == 16 || tile == 20 || IS_NAIL(tile)) return MATERIAL_SPRITE;
    return MATERIAL_WALL;
}

static void drawtile3d(int tile, int color, int x, int y) {
    if (view == CLASSIC) return;
    /* transparent tiles */
    if (tile == 64 || tile >= 252) return;

    matrix_push();

    /* text layer */
    if (textlayer[tile] || (y == 192 && x == 80 && tile == 16) /* pill on title screen */
        || (y == 208 && x == 80 && tile == 20) /* power pill on title screen */) {
        matrix_identity();
        matrix_scale(2.0 / SCREENWIDTH, 2.0 / SCREENWIDTH, 2.0 / SCREENWIDTH);
        render_material(MATERIAL_TEXT);
    } else {
        render_material(tile_material(tile));
    }

    color *= 4;

    x = x + 4 - (28 * 4);
    y = -(y + 4 - (36 * 4));

    matrix_translate(x, y, 0);
    draw_3d_tile(tile, color);
    matrix_pop();
}

/* The right half of each sprite is stored first. From the bottom, its strips
 * are in the order 0, 3, 2, 1. */
static void video_sprite_init(void) {
    int sprite, up, column;

    for (sprite = 0; sprite < 64; sprite++) {
        for (up = 0; up < 16; up++) {
            const Uint8 *strip = spriterom + 64 * sprite + 8 * ((4 - up / 4) % 4);

            for (column = 0; column < 8; column++) {
                sprites[sprite][up][column] = strip_pixel(strip, up % 4, column);
                sprites[sprite][up][column + 8] = strip_pixel(strip + 32, up % 4, column);
            }
        }
    }
}

/* a sprite as it is on the screen, x and y are its top left */
typedef struct {
    int sprite;
    int color;
    int x, y;
    bool flipx, flipy;
} SpriteInfo;

#define SPRITES 8

/* Positions are measured from the bottom right. The first three sprites are
 * shown a pixel further to the left than the rest. */
static SpriteInfo sprite_info(int number) {
    const Uint8 *shape = sprite_shapes + 2 * number;
    const Uint8 *position = sprite_positions + 2 * number;
    SpriteInfo s;

    s.sprite = shape[0] >> 2;
    s.flipx = (shape[0] & 2) != 0;
    s.flipy = (shape[0] & 1) != 0;
    s.color = shape[1] & 0x1f;
    s.x = SCREENWIDTH + 15 - position[0];
    s.y = SCREENHEIGHT - 16 - position[1];
    if (number < 3) s.x--;
    return s;
}

/* where sprites can be seen, the last pixel included */
#define MINX 0
#define MAXX (SCREENWIDTH - 1)
#define MINY (2 * 8)
#define MAXY (34 * 8 - 1)

static void drawsprite(int sprite, int color, bool flipx, bool flipy, int x, int y) {
    Uint32 *pixels;

    int pixel;
    int i = 0, j = 0, ti = 0, tj = 0;
    int minx = 0, maxx = 16;
    int miny = 0, maxy = 16;

    if (magictile >= 0 && magictile < 64) sprite = magictile;

    color *= 4;

    /* clip */
    if (x < MINX) minx = MINX - x;
    if (x + 16 > MAXX + 1) maxx = MAXX + 1 - x;
    if (y + 16 > MAXY + 1) maxy = MAXY + 1 - y;
    if (y < MINY) miny = MINY - y;

    pixels = (Uint32 *)video_buffer->pixels;
    pixels += ((y + miny) * SCREENWIDTH) + x;

    for (i = miny; i < maxy; i++) {
        ti = flipy ? i : (15 - i);
        for (j = minx; j < maxx; j++) {
            tj = flipx ? j : (15 - j);
            pixel = colortable[color + sprites[sprite][ti][tj]];
            if (pixel) pixels[j] = paldata[pixel];
        }
        pixels += SCREENWIDTH;
    }
}

static void drawsprite3d(int sprite, int color, bool flipx, bool flipy, int x, int y) {
    if (view == CLASSIC) return;

    if (magictile >= 0 && magictile < 64) sprite = magictile;

    /* disable pacman for 1st person view */
    if (view == FIRST_PERSON && IS_PACMAN(sprite, color)) return;

    if (color == 0) return;

    if ((x + 16) <= 0) return;
    if (x > MAXX) return;
    if (y > MAXY) return;
    if ((y + 16) <= 0) return;

    /* Some of its sprites can be off the screen, so draw all of it with the
     * first that isn't */
    if (IS_BIG_PACMAN(sprite)) {
        if (big_pacman_done) return;
        big_pacman_done = true;
    }

    color *= 4;
    x = x + 8 - (28 * 4);
    y = -(y + 8 - (36 * 4));

    matrix_push();
    matrix_translate(x, y, 0);
    if (flipx) FLIPX;
    if (flipy) FLIPY;

    render_material(MATERIAL_SPRITE);
    draw_3d_sprite(sprite, color);
    matrix_pop();
}

/* Pac-Man and the ghosts each carry a lamp of their own color */
static void place_lamps(void) {
    int i;
    bool big_pacman = false;

    render_lamps_off();
    for (i = 0; i < SPRITES; i++) {
        SpriteInfo s = sprite_info(i);
        int sprite = s.sprite, color = 4 * s.color, x = s.x, y = s.y;
        double dx = 0.0, dy = 0.0, z = 4.0;
        const double *rgb;

        if (color == 0 || x <= -16 || x > MAXX || y <= -16 || y > MAXY) continue;
        if (sprite == 28 || sprite == 29) {
            rgb = glcolors[color + 2]; /* scared ghost */
        } else if ((sprite >= 32 && sprite <= 39) || (sprite >= 44 && sprite <= 62) ||
                   (sprite >= 8 && sprite <= 11)) {
            rgb = glcolors[color + 3];
        } else if (IS_BIG_PACMAN(sprite) && !big_pacman) {
            rgb = glcolors[color + 1];
            big_pacman_middle(sprite, &dx, &dy);
            z = 12.0;
            big_pacman = true;
        } else {
            continue;
        }
        render_lamp(x + 8 - 28 * 4 + dx, -(y + 8 - 36 * 4) + dy, z, rgb[0], rgb[1], rgb[2]);
    }
}

/*----------------------------------------------------------------------------*/
#define COLUMNS (SCREENWIDTH / 8)
#define ROWS (SCREENHEIGHT / 8)

/* Where a tile is in the video memory. The maze is stored in columns, from the
 * right. The two rows above and below it are stored after and before it, also
 * from the right. All have 32 places, so rows have two spare at each end. */
static int tile_address(int column, int row) {
    int from_right = COLUMNS - 1 - column + 2;

    if (row < 2) return 0x3c0 + 32 * row + from_right;
    if (row >= ROWS - 2) return 32 * (row - (ROWS - 2)) + from_right;
    return 32 * from_right + row - 2;
}

/* Where the tiles after some text in a row are, or -1 if it isn't there. Letters are
 * the same as in ASCII. */
static int find_text(int row, const char *text) {
    int length = (int)SDL_strlen(text);
    int column, i;

    for (column = 0; column + length <= COLUMNS; column++) {
        for (i = 0; i < length; i++) {
            if (tile_numbers[tile_address(column + i, row)] != text[i]) break;
        }
        if (i == length) return column + length;
    }
    return -1;
}

int video_credits(void) {
    int column = find_text(ROWS - 1, "CREDIT");
    int credits = 0;

    if (column < 0) return find_text(ROWS - 1, "FREE") >= 0 ? 1 : -1;

    for (; column < COLUMNS; column++) {
        int tile = tile_numbers[tile_address(column, ROWS - 1)];

        if (tile >= '0' && tile <= '9') tile -= '0';
        if (tile < 10) credits = 10 * credits + tile;
    }
    return credits;
}

static void video_emulate_video(void) {
    int column, row, i;

    big_pacman_done = false;
    for (row = 0; row < ROWS; row++) {
        for (column = 0; column < COLUMNS; column++) {
            int address = tile_address(column, row);
            int tile = tile_numbers[address];
            int color = tile_colors[address] & 0x1f;

            if (tile_changed[address]) {
                tile_changed[address] = false;
                drawtile(tile, color, column * 8, row * 8);
            }
            drawtile3d(tile, color, column * 8, row * 8);
        }
    }

    if (style == STYLE_NIGHT && maze_shown) draw_floor();

    /* copy tile layer onto video_buffer */
    SDL_BlitSurface(tile_layer, &screenrect, video_buffer, &screenrect);

    /* lower numbers go on top */
    for (i = SPRITES - 1; i >= 0; i--) {
        SpriteInfo s = sprite_info(i);

        drawsprite(s.sprite, s.color, s.flipx, s.flipy, s.x, s.y);
        drawsprite3d(s.sprite, s.color, s.flipx, s.flipy, s.x, s.y);
    }
}

static void drawpacman2D(void) {
    render_picture(video_buffer->pixels, SCREENWIDTH, SCREENHEIGHT, PICTUREWIDTH, PICTUREHEIGHT);
}

void video_mouse_rot(double xrel, double yrel) {
    rotx = rotx + yrel / 4.0;
    rotz = rotz + xrel / 4.0;

    rotx = SDL_clamp(rotx, MINTILT, MAXTILT);
    rotz = SDL_clamp(rotz, MINTURN, MAXTURN);
}

static void video_isometric_view(void) {
    /* setup isometric view */
    matrix_identity();
    matrix_translate(0.0, 0.0, -2.75);
    matrix_rotate(rotx, 1, 0, 0);
    matrix_rotate(rotz, 0, 0, 1);
    matrix_scale(3.75 / SCREENWIDTH, 3.75 / SCREENWIDTH, 3.75 / SCREENWIDTH);
}

/* horz =
   2c
   2e


   both =
   30

   vert =
   2d
   2f

   dying=34-3f
*/
static double olddirection = -90.0;
static double playerx = 0.0;
static double playery = 0.0;
static double direction = -90.0;
static double playerheight = -8.0;
static void video_pacman_view(void) {
    SpriteInfo pacman;
    int i;

    for (i = SPRITES - 1; i >= 0; i--) {
        pacman = sprite_info(i);
        if (IS_PACMAN(pacman.sprite, pacman.color)) break;
    }

    /* stay where he was last if he isn't there */
    if (i >= 0) {
        int sprite = pacman.sprite;

        playerx = (28 * 4) - pacman.x - 8;
        playery = (36 * 4) - pacman.y - 8;

        /* face in pacmans directions (north) */
        if (sprite < 0x30) {
            if (sprite & 0x01) {
                if (pacman.flipy) {
                    /* north */
                    direction = 0;
                    input_direction(NORTH);
                } else {
                    /* south */
                    direction = 180;
                    input_direction(SOUTH);
                }
            } else {
                if (pacman.flipx) {
                    /* west */
                    direction = 270;
                    input_direction(WEST);
                } else {
                    /* east */
                    direction = 90;
                    input_direction(EAST);
                }
            }
        }

        /* change height on death */
        if (sprite < 0x34 || sprite > 0x3f) {
            playerheight = -8.0;
        } else {
            playerheight = -8.0 * (0x40 - sprite) / 12.0;
        }
    }

    /* scale for sprite and viewer */
    matrix_scale(3.0 * 8.0, 3.0 * 8.0, 3.0 * 8.0);
    matrix_translate(0, 0, -8.0);

    /* chase mode */
    if (view == CHASE_VIEW) {
        /* move slightly behind and up */
        matrix_translate(0, -8, -56.0);
        /* point down a little */
        matrix_rotate(20.0, 1, 0, 0);
    }

    if (olddirection != direction) {
        double diff = direction - olddirection;

        if (diff > 180.0 || diff < -180.0) diff = -diff;
        if (diff < 0)
            diff = -9.0;
        else
            diff = 9.0;
        direction = olddirection + diff;
        if (direction < 0) direction += 360.0;
        if (direction > 360) direction -= 360.0;
        olddirection = direction;
    }

    /* rotate to pacmans direction */
    matrix_rotate(direction, 0, 1, 0);

    /* move to pacmans position */
    matrix_translate(playerx, playerheight, playery);

    /* correct plane */
    matrix_rotate(-90, 1, 0, 0);
}

/* The picture is as tall as the window. In one narrower than RENDER_MINRATIO there
 * is room for it to grow, until it is as wide as the window. */
static double classic_size(void) {
    double ratio = (double)width / height;
    double widest = RENDER_MINRATIO * SCREENHEIGHT / SCREENWIDTH;

    return SDL_clamp(RENDER_MINRATIO / ratio, 1.0, widest);
}

void video_draw_screen(void) {
    choose_view();

    /* Clear the color and depth buffers. */
    render_begin(view == CLASSIC ? STYLE_FLAT : style);
    matrix_identity();

    /* setup view */
    if (display_mode >= FIRST_PERSON) {
        /* follows Pac-Man even when not used, to be in the right place afterwards */
        video_pacman_view();
    }
    if (view == THIRD_PERSON) {
        video_isometric_view();
    }

    /* the light stays still as the view turns */
    render_sun(-0.4, 0.5, 0.8);
    place_lamps();

    /* emulate pacman display hardware */
    video_emulate_video();
    /* The whole maze is seen from further away, so its glow is smaller. Otherwise
     * it fills the paths and hides the walls. */
    if (view == THIRD_PERSON) {
        render_finish(1.4, 0.25);
    } else {
        render_finish(1.0, 1.0);
    }

    /* draw 2D pacman display */
    if (view != CLASSIC) {
        matrix_identity();
        matrix_translate(-1.40, 1.00, 0.5);
        matrix_scale(0.75, 0.75, 0.75);
    } else {
        double size = classic_size();

        matrix_scale(size, size, 1.0);
        matrix_translate(-0.9, 1.4, 0.0);
        matrix_scale(3.2, 3.2, 1.0);
    }
    drawpacman2D();
    touch_draw();

    /* render frame */
    SDL_GL_SwapWindow(window);
}

/* SDL can save PNG from 3.4, older ones only BMP */
#if SDL_VERSION_ATLEAST(3, 4, 0)
#define SNAP_NAME "snap%04d.png"
#define SNAP_SAVE SDL_SavePNG
#else
#define SNAP_NAME "snap%04d.bmp"
#define SNAP_SAVE SDL_SaveBMP
#endif

void video_save_snapshot(void) {
    static int number = 0;
    char filename[30];
    SDL_Surface *picture = NULL;
    void *pixels = SDL_malloc(4 * width * height);

    /* the next that isn't there already */
    for (;; number++) {
        snprintf(filename, sizeof(filename), SNAP_NAME, number);
        if (!SDL_GetPathInfo(filename, NULL)) break;
    }

    if (pixels != NULL) {
        render_read_pixels(width, height, pixels);
        picture = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBX32, pixels, 4 * width);
    }
    /* OpenGL starts from the bottom */
    if (picture == NULL || !SDL_FlipSurface(picture, SDL_FLIP_VERTICAL) ||
        !SNAP_SAVE(picture, filename)) {
        fprintf(stderr, "Could not save %s: %s\n", filename, SDL_GetError());
    }
    SDL_DestroySurface(picture);
    SDL_free(pixels);
}
