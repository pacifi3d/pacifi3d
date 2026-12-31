/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * fruit.c
 *
 * OpenGL 3D models of the fruit, and of the Galaxian, bell and key
 *
 * They have the size and colors of the original pictures, but stand up on the
 * floor and turn. Here Z is the height above the floor, and a picture's left to
 * right is X.
 */

#include <SDL3/SDL.h>
#include <math.h>

#include "mesh.h"
#include "video.h"
#include "video3d.h"

#define TURN 1.5 /* degrees each frame, so four seconds to go round */

enum { CHERRY, STRAWBERRY, ORANGE, BELL, APPLE, MELON, GALAXIAN, KEY };

static double fruit_turn = 0.0;

/* one for each of the sprite's colors, the first is transparent */
static int models[FRUITS][4];

#define MAXPOINTS 9

/*---------------------------------------------------------------------------*/
/* Shapes. Each has its settings, then what gives its points to mesh_surface */

/* Round, from the bottom to the top. The outline has the radius and height at
 * evenly spaced points. */
static struct {
    double x, y;
    double depth; /* front to back, compared to its width */
    const double *radius, *height;
    int count;
} body;

static void place_body(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double r = SDL_max(smooth(body.radius, body.count, v * (body.count - 1)), 0.0);

    p[X] = body.x + r * cos(angle);
    p[Y] = body.y + r * sin(angle) * body.depth;
    p[Z] = smooth(body.height, body.count, v * (body.count - 1));
}

static void make_body(double x, double y, double depth, const double *radius, const double *height,
                      int count) {
    body.x = x;
    body.y = y;
    body.depth = depth;
    body.radius = radius;
    body.height = height;
    body.count = count;
    mesh_surface(place_body, 48, 32);
}

/* A bent rod through evenly spaced points. It only bends left, right, up and
 * down, but can lean forwards or back. */
static struct {
    double x[MAXPOINTS], z[MAXPOINTS];
    double thick[MAXPOINTS];
    double depth[MAXPOINTS]; /* front to back, compared to its thickness */
    double y1, y2;           /* at each end */
    int count;
} rod;

static void place_rod(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double t = v * (rod.count - 1), last = rod.count - 1;
    double t1 = SDL_max(t - 0.01, 0.0), t2 = SDL_min(t + 0.01, last);
    double dx = smooth(rod.x, rod.count, t2) - smooth(rod.x, rod.count, t1);
    double dz = smooth(rod.z, rod.count, t2) - smooth(rod.z, rod.count, t1);
    double length = sqrt(dx * dx + dz * dz);
    double thick = SDL_max(smooth(rod.thick, rod.count, t), 0.0);

    thick *= sqrt(1.0 - pow(2.0 * v - 1.0, 20.0)); /* close the ends */
    p[X] = smooth(rod.x, rod.count, t) - thick * cos(angle) * dz / length;
    p[Y] = rod.y1 + (rod.y2 - rod.y1) * v + thick * sin(angle) * smooth(rod.depth, rod.count, t);
    p[Z] = smooth(rod.z, rod.count, t) + thick * cos(angle) * dx / length;
}

/* points are pairs of X and Z. side is -1 to make a mirror image */
static void make_rod(const double (*points)[2], int count, double side, double y1, double y2,
                     double thick1, double thick2, double depth) {
    int i;

    for (i = 0; i < count; i++) {
        rod.x[i] = side * points[i][0];
        rod.z[i] = points[i][1];
        rod.thick[i] = thick1 + (thick2 - thick1) * i / (count - 1);
        rod.depth[i] = depth;
    }
    rod.count = count;
    rod.y1 = y1;
    rod.y2 = y2;
    mesh_surface(place_rod, 12, 32);
}

/* The same, but each point has its own thickness and depth, after its X and Z */
static void make_horn(const double (*points)[4], int count, double side) {
    int i;

    for (i = 0; i < count; i++) {
        rod.x[i] = side * points[i][0];
        rod.z[i] = points[i][1];
        rod.thick[i] = points[i][2];
        rod.depth[i] = points[i][3];
    }
    rod.count = count;
    rod.y1 = rod.y2 = 0.0;
    mesh_surface(place_rod, 32, 48);
}

/* a leaf from its stalk to its tip, which curls down */
static struct {
    double x, y, z;
    double length, width;
    double angle; /* the way it points, around the fruit */
    double rise, droop;
} leaf;

static void place_leaf(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double along = leaf.length * v;
    double across = leaf.width * sin(SDL_PI_D * pow(v, 0.8)) * cos(angle);
    double thick = 0.3 * sin(SDL_PI_D * v) * sin(angle);

    p[X] = leaf.x + along * cos(leaf.angle) - across * sin(leaf.angle);
    p[Y] = leaf.y + along * sin(leaf.angle) + across * cos(leaf.angle);
    /* the edges are higher than the middle */
    p[Z] = leaf.z + leaf.rise * v - leaf.droop * v * v + 0.15 * across * across + thick;
}

static void make_leaf(double x, double y, double z, double length, double width, double angle,
                      double rise, double droop) {
    leaf.x = x;
    leaf.y = y;
    leaf.z = z;
    leaf.length = length;
    leaf.width = width;
    leaf.angle = angle;
    leaf.rise = rise;
    leaf.droop = droop;
    mesh_surface(place_leaf, 16, 16);
}

/*---------------------------------------------------------------------------*/

static void make_cherry(void) {
    static const double radius[] = {0.0, 1.6, 2.8, 3.1, 2.6, 1.3, 0.0};
    static const double left[] = {2.6, 2.8, 3.9, 5.5, 7.2, 8.1, 7.6};
    static const double right[] = {0.0, 0.2, 1.3, 2.9, 4.6, 5.5, 5.0};
    static const double left_stem[][2] = {{-3.0, 7.3}, {-1.6, 9.4}, {1.0, 10.8}, {4.6, 11.8}};
    static const double right_stem[][2] = {{2.2, 4.7}, {2.6, 7.2}, {3.4, 9.6}, {4.6, 11.8}};
    static const double top[][2] = {{3.9, 11.4}, {4.7, 11.8}, {5.5, 12.0}};

    models[CHERRY][1] = mesh_new();
    make_body(-3.0, 0.8, 1.0, radius, left, 7);
    make_body(2.2, -0.8, 1.0, radius, right, 7);
    models[CHERRY][2] = mesh_new();
    make_rod(left_stem, 4, 1.0, 0.8, 0.0, 0.4, 0.45, 1.0);
    make_rod(right_stem, 4, 1.0, -0.8, 0.0, 0.4, 0.45, 1.0);
    make_rod(top, 3, 1.0, 0.0, 0.0, 0.8, 0.8, 1.0);
}

static const double strawberry_radius[] = {0.0, 1.7, 3.4, 4.8, 5.4, 5.0, 3.2, 0.0};
static const double strawberry_height[] = {0.0, 0.7, 2.4, 4.6, 6.8, 8.6, 9.6, 9.6};

static void make_strawberry(void) {
    static const double stem[][2] = {{0.0, 9.4}, {0.1, 10.6}, {0.5, 11.8}};
    int row, i;

    models[STRAWBERRY][1] = mesh_new();
    make_body(0.0, 0.0, 0.9, strawberry_radius, strawberry_height, 8);

    models[STRAWBERRY][2] = mesh_new();
    for (i = 0; i < 7; i++) {
        make_leaf(0.0, 0.0, 9.9, 4.9, 1.2, 2.0 * SDL_PI_D * i / 7.0, 1.8, 2.5);
    }

    models[STRAWBERRY][3] = mesh_new();
    make_rod(stem, 3, 1.0, 0.0, 0.0, 0.5, 0.6, 1.0);
    /* seeds, with those of each row between those of the last */
    for (row = 0; row < 4; row++) {
        static const int seeds[] = {5, 7, 9, 9};
        double t = 1.5 + row;
        double r = smooth(strawberry_radius, 8, t);

        for (i = 0; i < seeds[row]; i++) {
            double angle = 2.0 * SDL_PI_D * (i + 0.5 * (row & 1)) / seeds[row];

            mesh_sphere(r * cos(angle), 0.9 * r * sin(angle), smooth(strawberry_height, 8, t), 0.42,
                        8, 6);
        }
    }
}

static void make_orange(void) {
    static const double radius[] = {0.0, 2.9, 5.2, 6.0, 5.4, 3.2, 1.0, 0.0};
    static const double height[] = {0.0, 0.3, 2.0, 4.6, 7.3, 9.1, 9.2, 8.8};
    static const double stem[][2] = {{0.0, 8.6}, {-0.1, 9.7}, {-0.4, 10.8}};

    models[ORANGE][1] = mesh_new();
    make_body(0.0, 0.0, 1.0, radius, height, 8);
    models[ORANGE][2] = mesh_new();
    make_leaf(0.0, 0.0, 9.8, 5.4, 1.7, 0.0, 4.2, 2.6);
    models[ORANGE][3] = mesh_new();
    make_rod(stem, 3, 1.0, 0.0, 0.0, 0.8, 0.6, 1.0);
}

/* The outside is yellow, and what can be seen from below is blue */
static void make_bell(void) {
    static const double radius[] = {6.0, 5.2, 4.5, 4.2, 3.9, 3.0, 1.4, 0.0};
    static const double height[] = {1.9, 3.2, 5.2, 7.2, 9.0, 10.8, 11.8, 12.0};
    static const double band_radius[] = {5.4, 5.9, 6.2, 5.9};
    static const double band_height[] = {1.2, 1.1, 1.7, 2.4};
    static const double inside_radius[] = {5.5, 3.0, 0.0};
    static const double inside_height[] = {1.3, 2.2, 2.4};

    models[BELL][1] = mesh_new();
    make_body(0.0, 0.0, 1.0, radius, height, 8);
    mesh_sphere(0.0, 0.0, 12.4, 1.1, 16, 12);
    models[BELL][2] = mesh_new();
    make_body(0.0, 0.0, 1.0, band_radius, band_height, 4);
    make_body(0.0, 0.0, 1.0, inside_radius, inside_height, 3);
    models[BELL][3] = mesh_new();
    mesh_sphere(0.0, 0.0, 1.5, 1.5, 24, 16);
}

/* An apple grows unevenly. One shoulder is higher and fuller than the other, and
 * it stands on five bumps, of which some are bigger. */
static void place_apple(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;
    double up, down, out, wide;

    place_body(u, v, p);
    up = SDL_clamp(p[Z] / 11.0, 0.0, 1.0);
    down = (1.0 - up) * (1.0 - up);
    out = sqrt(p[X] * p[X] + p[Y] * p[Y]) / 6.0;
    wide = 1.0 + 0.05 * cos(angle - 2.7) + 0.03 * cos(2.0 * angle + 0.8) +
           down * (0.04 * cos(5.0 * angle + 0.5) + 0.05 * cos(angle + 0.6));

    p[X] = p[X] * wide - 0.3 * up * up;
    p[Y] *= wide;
    p[Z] += 0.45 * up * up * out * cos(angle - 2.7) +
            0.45 * down * out * (1.0 - cos(5.0 * angle + 0.5));
}

static void make_apple(void) {
    static const double radius[] = {0.0, 1.6, 3.6, 5.3, 6.0, 5.3, 2.7, 0.0};
    static const double height[] = {1.2, 0.0, 0.7, 3.2, 6.6, 9.8, 10.9, 9.0};
    static const double stem[][2] = {{-0.4, 8.6}, {-0.4, 10.8}, {0.7, 12.7}};

    models[APPLE][1] = mesh_new();
    body.x = body.y = 0.0;
    body.depth = 1.0;
    body.radius = radius;
    body.height = height;
    body.count = 8;
    mesh_surface(place_apple, 64, 40);
    models[APPLE][2] = mesh_new();
    make_rod(stem, 3, 1.0, 0.0, 0.0, 0.5, 0.7, 1.0);
}

/* The skin of a melon is covered by a fine net. Points are spread all over it, and
 * the net's ridges go halfway between each point and those around it. */
#define MELONSIZE 5.5
#define NETPOINTS 2000
#define NETREACH 0.2 /* points further away than this aren't neighbors */
#define NETCORNERS 24
#define RIDGE 0.08 /* how high they are */

static double net_points[NETPOINTS][3]; /* on a ball with a radius of 1 */

static double dot(const double *a, const double *b) {
    return a[X] * b[X] + a[Y] * b[Y] + a[Z] * b[Z];
}

/* From -1 to 1. The same each time, so that the melon always looks the same. */
static double uneven(void) {
    static Uint32 number = 1980;

    number = number * 1664525 + 1013904223;
    return (number >> 16) / 32767.5 - 1.0;
}

static void place_net_points(void) {
    int i;

    /* a spiral from the bottom to the top spaces them equally */
    for (i = 0; i < NETPOINTS; i++) {
        double z = SDL_clamp((2.0 * i + 1.0 + 40.0 * uneven()) / NETPOINTS - 1.0, -1.0, 1.0);
        double angle = 2.399963 * i + 0.025 * uneven() / sqrt(1.01 - z * z);

        net_points[i][X] = sqrt(1.0 - z * z) * cos(angle);
        net_points[i][Y] = sqrt(1.0 - z * z) * sin(angle);
        net_points[i][Z] = z;
    }
}

/* The area around a point which is nearer to it than to any other. Each side has
 * the number of the point that is across it. */
typedef struct {
    double corners[NETCORNERS][3];
    int across[NETCORNERS]; /* from this corner to the next */
    int count;
} net_cell;

/* leave only what is nearer to the first point */
static void cut_cell(net_cell *cell, int point, int other) {
    net_cell old = *cell;
    double away[3];
    int i, j;

    for (j = 0; j < 3; j++) away[j] = net_points[point][j] - net_points[other][j];
    cell->count = 0;
    for (i = 0; i < old.count; i++) {
        const double *a = old.corners[i], *b = old.corners[(i + 1) % old.count];
        double da = dot(a, away), db = dot(b, away);

        if (cell->count > NETCORNERS - 2) break;
        if (da >= 0.0) {
            memcpy(cell->corners[cell->count], a, sizeof(old.corners[i]));
            cell->across[cell->count++] = old.across[i];
        }
        if ((da >= 0.0) != (db >= 0.0)) {
            for (j = 0; j < 3; j++) {
                cell->corners[cell->count][j] = a[j] + (b[j] - a[j]) * da / (da - db);
            }
            cell->across[cell->count++] = da >= 0.0 ? other : old.across[i];
        }
    }
}

static void find_cell(net_cell *cell, int point) {
    const double *p = net_points[point];
    double flat = sqrt(p[X] * p[X] + p[Y] * p[Y]);
    double east[3], north[3];
    int i, j;

    east[X] = -p[Y] / flat;
    east[Y] = p[X] / flat;
    east[Z] = 0.0;
    north[X] = -p[Z] * east[Y];
    north[Y] = p[Z] * east[X];
    north[Z] = flat;

    /* start with a square that is too big */
    cell->count = 4;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) {
            cell->corners[i][j] = p[j] + (i == 0 || i == 3 ? NETREACH : -NETREACH) * east[j] +
                                  (i < 2 ? NETREACH : -NETREACH) * north[j];
        }
        cell->across[i] = -1;
    }
    for (i = 0; i < NETPOINTS; i++) {
        if (i != point && dot(p, net_points[i]) > cos(NETREACH)) cut_cell(cell, point, i);
    }
}

/* Changes a ball with a radius of 1 to a melon, with height above its skin. It is
 * taller than it is wide, fuller below the middle, and has a dip for the stalk. */
static void shape_melon(const double *ball, double height, double *p) {
    double x = ball[X], y = ball[Y], z = ball[Z];
    double size = MELONSIZE + height;
    double wide = 0.98 - 0.05 * z + 0.02 * x + 0.05 * x * y;

    p[X] = size * x * wide;
    p[Y] = size * y * wide;
    p[Z] = 5.8 + size * z * (1.06 + 0.03 * x) - 0.45 * exp((z - 1.0) * 25.0);
}

static void place_melon(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u, up = SDL_PI_D * (v - 0.5);
    double ball[3];

    ball[X] = cos(up) * cos(angle);
    ball[Y] = cos(up) * sin(angle);
    ball[Z] = sin(up);
    shape_melon(ball, 0.0, p);
}

/* a point on the skin or on top of a ridge. Its slope faces the middle of the cell. */
static void net_vertex(const double *corner, const double *middle, double inwards, double height) {
    double p[3], n[3], size;
    int i;

    for (i = 0; i < 3; i++) p[i] = corner[i] + (middle[i] - corner[i]) * inwards;
    size = sqrt(dot(p, p));
    for (i = 0; i < 3; i++) {
        p[i] /= size;
        n[i] = p[i] + (inwards > 0.0 ? 18.0 * (middle[i] - corner[i]) : 0.0);
    }
    size = sqrt(dot(n, n));
    mesh_normal3f(n[X] / size, n[Y] / size, n[Z] / size);
    shape_melon(p, height, n);
    mesh_vertex3fv(n);
}

/* a few ridges are white */
static void make_net(bool white) {
    int point, i;

    for (point = 0; point < NETPOINTS; point++) {
        net_cell cell;

        find_cell(&cell, point);
        for (i = 0; i < cell.count; i++) {
            const double *a = cell.corners[i], *b = cell.corners[(i + 1) % cell.count];

            /* the same from both sides */
            if ((point * cell.across[i] % 997 % 9 == 0) != white) continue;
            mesh_begin(MESH_QUADS);
            net_vertex(a, net_points[point], 0.0, RIDGE);
            net_vertex(b, net_points[point], 0.0, RIDGE);
            net_vertex(b, net_points[point], 0.33, -0.01);
            net_vertex(a, net_points[point], 0.33, -0.01);
        }
    }
}

static void make_melon(void) {
    static const double stem[][2] = {{0.0, 10.9}, {0.05, 11.6}, {0.0, 12.2}};
    static const double bar[][2] = {{-2.8, 13.0}, {-1.4, 12.4}, {0.4, 12.2}, {2.4, 12.2}};

    models[MELON][2] = mesh_new();
    mesh_surface(place_melon, 64, 48);
    place_net_points();
    models[MELON][1] = mesh_new();
    make_rod(stem, 3, 1.0, 0.0, 0.0, 0.45, 0.35, 1.0);
    make_rod(bar, 4, 1.0, 0.0, 0.0, 0.28, 0.35, 1.0);
    make_net(false);
    models[MELON][3] = mesh_new();
    make_net(true);
}

/* The Galaxian is a craft seen from above, with its nose at the top of the
 * picture. Its back is to the front of the maze when it isn't turned. */

/* The cockpit sticks out in front of the wings, and has a window each side of
 * the fin. They are set into it, so it must be the last rod that was made. */
static double window_side;

/* size is 1 at the edge of the window, and off is the height above the cockpit */
static void on_window(double angle, double size, double off, double *p) {
    double along = size * cos(angle), across = size * sin(angle) * pow(fabs(sin(angle)), 0.7);
    double u = (-90.0 - window_side * (36.0 - 12.0 * along + 22.0 * across)) / 360.0;
    double v = 0.69 + 0.235 * along;
    double other[3], length = 0.0;
    int i;

    place_rod(u, v, p);
    place_rod(u + 0.5, v, other); /* the far side of the cockpit */
    for (i = 0; i < 3; i++) {
        other[i] = p[i] - other[i];
        length += other[i] * other[i];
    }
    length = sqrt(length);
    for (i = 0; i < 3; i++) p[i] += off * other[i] / length;
}

static void place_window(double u, double v, double *p) {
    on_window(-window_side * 2.0 * SDL_PI_D * u, v, 0.08 + 0.12 * (1.0 - v * v), p);
}

static void place_frame(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u;

    on_window(-window_side * 2.0 * SDL_PI_D * v, 1.06 + 0.12 * cos(angle), 0.2 * sin(angle), p);
}

/* a flat triangle, whose front has its points anticlockwise */
static void make_triangle(const double *a, const double *b, const double *c) {
    double p[3], q[3];
    int i;

    for (i = 0; i < 3; i++) {
        p[i] = b[i] - a[i];
        q[i] = c[i] - a[i];
    }
    mesh_begin(MESH_TRIANGLE_FAN);
    mesh_normal3f(p[Y] * q[Z] - p[Z] * q[Y], p[Z] * q[X] - p[X] * q[Z], p[X] * q[Y] - p[Y] * q[X]);
    mesh_vertex3fv(a);
    mesh_vertex3fv(b);
    mesh_vertex3fv(c);
}

/* the fin is a straight dart, from the nose to a point above the back */
static void make_fin(void) {
    static const double nose[] = {0.0, -0.2, 11.4}, tip[] = {0.0, -2.45, 4.0};
    static const double under[] = {0.0, -0.7, 5.6};
    static const double left[] = {-0.6, -1.35, 6.4}, right[] = {0.6, -1.35, 6.4};

    make_triangle(nose, left, tip);
    make_triangle(nose, tip, right);
    make_triangle(nose, under, left);
    make_triangle(nose, right, under);
    make_triangle(tip, left, under);
    make_triangle(tip, under, right);
}

static void make_galaxian(void) {
    static const double wings[][4] = {
        {-5.0, 9.2, 0.8, 0.65},   {-4.6, 7.7, 1.05, 0.65}, {-3.4, 6.7, 1.35, 0.6},
        {-1.75, 6.2, 1.65, 0.54}, {0.0, 6.1, 1.8, 0.65},   {1.75, 6.2, 1.65, 0.54},
        {3.4, 6.7, 1.35, 0.6},    {4.6, 7.7, 1.05, 0.65},  {5.0, 9.2, 0.8, 0.65}};
    static const double cockpit[][4] = {{0.0, 5.0, 1.8, 0.5},
                                        {0.0, 6.55, 2.8, 0.418},
                                        {0.0, 8.1, 2.75, 0.353},
                                        {0.0, 9.65, 1.8, 0.322},
                                        {0.0, 11.2, 0.3, 0.43}};
    static const double claw[][4] = {{5.0, 8.6, 1.0, 0.75},
                                     {5.3, 9.7, 0.85, 0.75},
                                     {5.2, 10.8, 0.55, 0.75},
                                     {4.6, 12.0, 0.05, 0.75}};
    static const double tail[][4] = {
        {0.0, 5.0, 0.75, 1.0}, {0.0, 3.4, 0.65, 1.0}, {0.0, 1.8, 0.8, 1.0}, {0.0, 0.0, 0.7, 1.0}};
    /* from inside the wing to the tip of each fin */
    static const double fins[5][2][2] = {{{4.9, 8.3}, {7.2, 8.0}},
                                         {{4.5, 7.3}, {6.8, 5.9}},
                                         {{3.8, 6.7}, {5.7, 4.2}},
                                         {{2.9, 6.3}, {4.3, 3.1}},
                                         {{1.9, 6.0}, {2.7, 2.5}}};
    int side, i;

    models[GALAXIAN][1] = mesh_new();
    for (side = -1; side <= 1; side += 2) {
        make_horn(claw, 4, side);
        for (i = 0; i < 5; i++) make_rod(fins[i], 2, side, 0.0, 0.0, 1.7, 0.05, 0.2);
    }
    models[GALAXIAN][3] = mesh_new();
    make_horn(tail, 4, 1.0);
    make_horn(wings, 9, 1.0);
    make_horn(cockpit, 5, 1.0);
    for (window_side = -1.0; window_side <= 1.0; window_side += 2.0) {
        mesh_surface(place_frame, 16, 64);
    }
    models[GALAXIAN][2] = mesh_new();
    for (window_side = -1.0; window_side <= 1.0; window_side += 2.0) {
        mesh_surface(place_window, 48, 16);
    }
    make_fin();
}

/* the key's handle has a slot near the top */
static void place_handle(double u, double v, double *p) {
    double angle = 2.0 * SDL_PI_D * u, round = 2.0 * SDL_PI_D * v;
    double c = cos(angle), s = sin(angle);
    double square = 1.0 / pow(pow(fabs(c), 3.0) + pow(fabs(s), 3.0), 1.0 / 3.0);
    double x1 = 1.5 * c, z1 = 10.8 + 0.6 * s; /* the slot */
    double x2 = 3.7 * square * c, z2 = 9.8 + 2.6 * square * s;
    double out = 0.5 + 0.5 * cos(round);

    p[X] = x1 + (x2 - x1) * out;
    p[Y] = 1.0 * sin(round);
    p[Z] = z1 + (z2 - z1) * out;
}

/* A flat shape with four corners, anticlockwise from its front */
static void make_flat(const double *a, const double *b, const double *c, const double *d) {
    make_triangle(a, b, c);
    make_triangle(a, c, d);
}

#define BLADETOP 8.4
#define BLADETHICK 0.6 /* half of it */

/* The blade has a groove along each side, which aren't opposite each other. This is
 * how deep one is, where x is measured from its middle. */
static double groove(double x) { return BLADETHICK * SDL_clamp((0.55 - fabs(x)) / 0.5, 0.0, 1.0); }

/* A corner of the blade, side is -1 for the front and 1 for the back. The part with
 * the teeth is half as thick, as the back of it is cut away. */
static void place_blade(double x, double z, int side, double *p) {
    p[X] = x;
    if (side == -1) {
        p[Y] = groove(x + 0.2) - BLADETHICK;
    } else {
        p[Y] = BLADETHICK * (1.0 - SDL_clamp((x - 0.35) / 0.3, 0.0, 1.0)) - groove(x + 1.0);
    }
    p[Z] = z;
}

/* The part with the grooves, which go all the way to the point at the bottom. It is
 * in strips from left to right, between each place where something changes. */
static void make_blade(void) {
    static const double at[] = {-1.7,  -1.55, -1.05, -0.95, -0.75, -0.45, -0.4,
                                -0.25, -0.15, 0.0,   0.35,  0.65,  0.9};
    double front[4][3], back[4][3];
    int i, j;

    for (i = 0; i < (int)SDL_arraysize(at) - 1; i++) {
        for (j = 0; j < 4; j++) {
            double x = at[j == 1 || j == 2 ? i + 1 : i];
            double z = j >= 2 ? BLADETOP : x < -0.4 ? -1.2 * (x + 0.4) / 1.3 : SDL_max(x, 0.0);

            place_blade(x, z, -1, front[j]);
            place_blade(x, z, 1, back[j]);
        }
        make_flat(front[0], front[1], front[2], front[3]);
        make_flat(back[1], back[0], back[3], back[2]);
        make_flat(back[0], back[1], front[1], front[0]);
        if (i == 0) make_flat(back[0], front[0], front[3], back[3]);
    }
}

/* The rest of it, where the right edge is at each height. It overlaps the strips, so
 * that nothing shows between them. */
static void make_teeth(void) {
    static const double edge[][2] = {
        {0.9, 0.9}, {1.2, 1.2}, {1.55, 1.6}, {1.3, 2.0},  {1.95, 2.7}, {1.35, 3.4},    {1.55, 3.8},
        {1.0, 4.4}, {1.6, 5.1}, {1.3, 5.6},  {1.95, 6.3}, {1.4, 7.0},  {1.4, BLADETOP}};
    double front[4][3], back[4][3];
    int i, j;

    for (i = 0; i < (int)SDL_arraysize(edge) - 1; i++) {
        for (j = 0; j < 4; j++) {
            const double *end = edge[j >= 2 ? i + 1 : i];
            double x = j == 1 || j == 2 ? end[0] : 0.7;

            place_blade(x, end[1], -1, front[j]);
            place_blade(x, end[1], 1, back[j]);
        }
        make_flat(front[0], front[1], front[2], front[3]);
        make_flat(back[1], back[0], back[3], back[2]);
        make_flat(front[1], back[1], back[2], front[2]);
    }
}

static void make_key(void) {
    models[KEY][2] = mesh_new();
    mesh_surface(place_handle, 64, 24);
    models[KEY][3] = mesh_new();
    make_blade();
    make_teeth();
}

void construct_fruit(void) {
    int i, j;

    for (i = 0; i < FRUITS; i++) {
        for (j = 0; j < 4; j++) models[i][j] = -1; /* not every color is used */
    }
    make_cherry();
    make_strawberry();
    make_orange();
    make_bell();
    make_apple();
    make_melon();
    make_galaxian();
    make_key();
}

/* There is only ever one, which is drawn once each frame */
void draw_fruit(int sprite, int color) {
    int i;

    fruit_turn = fmod(fruit_turn + TURN, 360.0);
    matrix_push();
    matrix_translate(0.0, 0.0, -RADIUS);
    matrix_rotate(fruit_turn, 0.0, 0.0, 1.0);
    for (i = 1; i < 4; i++) {
        if (models[sprite][i] == -1) continue;
        COLORGL(i);
        mesh_draw(models[sprite][i]);
    }
    matrix_pop();
}
