/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

#include "video3d.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "mesh.h"

typedef void (*draw_gl_obj)(int num, int color);

static draw_gl_obj tileptr[256];
static draw_gl_obj spriteptr[64];

static int pill_model;
static int powerpill_model;
static int floor_model;

/* each tile is extruded to four models */
/* one for each colour */
static int extrudedtiles[256][4];
static int extrudedsprites[64][4];

static void blank(int tile, int color) { return; }

static void init_pill(void) {
    pill_model = mesh_new();
    mesh_sphere(0.0, 0.0, 0.0, 1.0, SLICES, STACKS);
}

static void init_powerpill(void) {
    powerpill_model = mesh_new();
    mesh_sphere(0.0, 0.0, 0.0, 4.0, SLICES, STACKS);
}

/* under the maze, for lamps to shine on */
static void init_floor(void) {
    floor_model = mesh_new();
    mesh_begin(MESH_QUADS);
    mesh_normal3f(0.0, 0.0, 1.0);
    mesh_vertex3f(-112.0, -128.0, -8.0);
    mesh_vertex3f(-112.0, 120.0, -8.0);
    mesh_vertex3f(112.0, 120.0, -8.0);
    mesh_vertex3f(112.0, -128.0, -8.0);
}

void draw_floor(void) {
    render_material(MATERIAL_FLOOR);
    render_color(0.48, 0.48, 0.53);
    mesh_draw(floor_model);
}

static void pill(int tile, int color) {
    if (colortable[color + 1] == 0) return; /* blinked off */
    COLORGL(1);
    mesh_draw(pill_model);
}

static void powerpill(int tile, int color) {
    if (colortable[color + 1] == 0) return; /* blinked off */
    COLORGL(1);
    mesh_draw(powerpill_model);
}

/* Tiles that make up a wall touch each other. Faces there would be exactly as near
 * as the edge of the next tile, and show through here and there, so they are set
 * back by this much. Sprites don't join up, so theirs meet the top exactly. */
#define SETBACK 0.05

/* There is no bottom, as every view is from above */
static void draw_top(double x1, double x2, double y1, double y2) {
    mesh_begin(MESH_QUADS);
    mesh_normal3f(0.0, 0.0, 1.0);
    mesh_vertex3f(x1, y1, 0.5);
    mesh_vertex3f(x1, y2, 0.5);
    mesh_vertex3f(x2, y2, 0.5);
    mesh_vertex3f(x2, y1, 0.5);
}

/* A side that faces dx, dy. It is at a place in that direction, and goes from one
 * place to another across it. */
static void draw_side(int dx, int dy, double at, double from, double to, double setback) {
    double z = 0.5 - setback;

    at -= (dx + dy) * setback;
    from += setback;
    to -= setback;

    mesh_begin(MESH_QUADS);
    mesh_normal3f(dx, dy, 0.0);
    if (dx != 0) {
        mesh_vertex3f(at, from, -z);
        mesh_vertex3f(at, from, z);
        mesh_vertex3f(at, to, z);
        mesh_vertex3f(at, to, -z);
    } else {
        mesh_vertex3f(from, at, -z);
        mesh_vertex3f(from, at, z);
        mesh_vertex3f(to, at, z);
        mesh_vertex3f(to, at, -z);
    }
}

/* whether a pixel of a square picture is this color, false if outside of it */
static bool has_color(const Uint8 *picture, int size, int x, int y, int color) {
    /* x values are flipped */
    return x >= 0 && x < size && y >= 0 && y < size && picture[y * size + size - 1 - x] == color;
}

/* the sides in one direction, where the next pixel is another color */
static void extrude_sides(const Uint8 *picture, int size, int color, int dx, int dy) {
    int line, i;

    for (line = 0; line < size; line++) {
        int next = line + dx + dy;
        double setback = size == 8 && (next < 0 || next >= size) ? SETBACK : 0.0;
        int from = -1; /* where the side starts, if there is one */

        for (i = 0; i <= size; i++) {
            int x = dx != 0 ? line : i;
            int y = dx != 0 ? i : line;

            if (has_color(picture, size, x, y, color) &&
                !has_color(picture, size, x + dx, y + dy, color)) {
                if (from == -1) from = i;
            } else if (from != -1) {
                draw_side(dx, dy, SDL_max(line, next) - size / 2, from - size / 2, i - size / 2,
                          setback);
                from = -1;
            }
        }
    }
}

/* Makes a model for each of the four colors in a square picture. Pixels are
 * joined into boxes, first along each row and then with the rows after it. Their
 * sides are only where the color ends. */
static void extrude(const void *picture, int size, int models[4]) {
    int x1, y1, x2, y2, color;
    Uint8 pixels[16 * 16];

    for (color = 0; color < 4; color++) {
        memcpy(pixels, picture, size * size);
        models[color] = mesh_new();
        for (y1 = 0; y1 < size; y1++) {
            Uint8 *row = pixels + y1 * size;

            x1 = -1; /* where the box starts, if there is one */
            for (x2 = 0; x2 <= size; x2++) {
                if (has_color(pixels, size, x2, y1, color)) {
                    if (x1 == -1) x1 = x2;
                } else if (x1 != -1) {
                    /* the same pixels in the rows after can be in this box */
                    for (y2 = y1 + 1; y2 < size; y2++) {
                        Uint8 *next = pixels + y2 * size;

                        if (memcmp(row + size - x2, next + size - x2, x2 - x1) != 0) break;
                        memset(next + size - x2, 255, x2 - x1);
                    }
                    draw_top(x1 - size / 2, x2 - size / 2, y1 - size / 2, y2 - size / 2);
                    x1 = -1;
                }
            }
        }
        extrude_sides(picture, size, color, 1, 0);
        extrude_sides(picture, size, color, -1, 0);
        extrude_sides(picture, size, color, 0, 1);
        extrude_sides(picture, size, color, 0, -1);
    }
}

/* black is transparent */
static void draw_extruded_tile(int tile, int color) {
    int i;

    for (i = 0; i < 4; i++) {
        if (paldata2[color + i] == 0) continue;
        COLORGL(i);
        mesh_draw(extrudedtiles[tile][i]);
    }
}

static void draw_extruded_sprite(int sprite, int color) {
    int i;

    for (i = 0; i < 4; i++) {
        if (colortable[color + i] == 0) continue;
        COLORGL(i);
        mesh_draw(extrudedsprites[sprite][i]);
    }
}

void draw_3d_tile(int tile, int color) { tileptr[tile](tile, color); }

void draw_3d_sprite(int sprite, int color) { spriteptr[sprite](sprite, color); }

void init_pacman_3d_objs(void) {
    int i;

    for (i = 0; i < 256; i++) {
        tileptr[i] = draw_extruded_tile;
    }
    for (i = 0; i < 64; i++) {
        spriteptr[i] = draw_extruded_sprite;
    }

    tileptr[16] = pill;
    tileptr[20] = powerpill;

    for (i = 0; i < 64; i++) {
        if (IS_BIG_PACMAN(i)) spriteptr[i] = draw_big_pacman;
        if (IS_FRUIT(i)) spriteptr[i] = draw_fruit;
    }

    for (i = 0; i < 256; i++) {
        if (IS_NAIL(i)) tileptr[i] = draw_nail;
    }

    spriteptr[8] = draw_patched_ghost;
    spriteptr[9] = draw_patched_ghost;
    spriteptr[10] = draw_bare_ghost;
    spriteptr[11] = draw_bare_ghost;
    spriteptr[12] = draw_dragged_sheet;
    spriteptr[13] = draw_dragged_sheet;
    spriteptr[50] = draw_torn_ghost; /* looks up */
    spriteptr[51] = draw_torn_ghost; /* looks at the tear */

    spriteptr[28] = draw_scared_ghost; /* scared ghost 1 */
    spriteptr[29] = draw_scared_ghost; /* scared ghost 2 */

    spriteptr[30] = blank;
    spriteptr[31] = blank;

    spriteptr[32] = draw_ghost; /* eyes right 1 */
    spriteptr[33] = draw_ghost; /* eyes right 2 */
    spriteptr[34] = draw_ghost; /* eyes down  1 */
    spriteptr[35] = draw_ghost; /* eyes down  2 */
    spriteptr[36] = draw_ghost; /* eyes left  1 */
    spriteptr[37] = draw_ghost; /* eyes left  2 */
    spriteptr[38] = draw_ghost; /* eyes up    1 */
    spriteptr[39] = draw_ghost; /* eyes up    2 */
    /* 40 = 200 */
    /* 41 = 400 */
    /* 42 = 800 */
    /* 43 = 1600 */
    spriteptr[44] = draw_pacman; /* left wide */
    spriteptr[45] = draw_pacman; /* down wide */
    spriteptr[46] = draw_pacman; /* left narrow */
    spriteptr[47] = draw_pacman; /* down narrow */
    spriteptr[48] = draw_pacman; /* whole */

    spriteptr[52] = draw_pacman; /* die 1 */
    spriteptr[53] = draw_pacman; /* die 2 */
    spriteptr[54] = draw_pacman; /* die 3 */
    spriteptr[55] = draw_pacman; /* die 4 */
    spriteptr[56] = draw_pacman; /* die 5 */
    spriteptr[57] = draw_pacman; /* die 6 */
    spriteptr[58] = draw_pacman; /* die 7 */
    spriteptr[59] = draw_pacman; /* die 8 */
    spriteptr[60] = draw_pacman; /* die 9 */
    spriteptr[61] = draw_pacman; /* die 10 */
    spriteptr[62] = draw_pacman; /* die 11 */

    spriteptr[63] = blank; /* blank */

    for (i = 0; i < 256; i++) extrude(tiles[i], 8, extrudedtiles[i]);
    for (i = 0; i < 64; i++) extrude(sprites[i], 16, extrudedsprites[i]);
    construct_pacman();
    construct_ghost();
    construct_torn_ghost();
    construct_fruit();
    init_pill();
    init_powerpill();
    init_floor();
    mesh_upload();
}
