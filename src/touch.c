/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * touch.c
 *
 * A joystick at the bottom. Tap elsewhere for a coin and to start, and drag with two
 * fingers to tilt the maze. A tap also shows buttons for a while, for what
 * has no other place.
 */

#include "touch.h"

#ifdef SDL_PLATFORM_EMSCRIPTEN
#include <emscripten.h>
#endif

#include "pacifi3d.h"

/* Sizes are in units of 1/160 inch or so, whatever the screen */
#define BASE 60.0     /* radius of the joystick, */
#define REACH 75.0    /* how near its middle a touch must begin, */
#define BALL 25.0     /* and of its ball */
#define TRAVEL 38.0   /* how far that goes */
#define MIDDLE 12.0   /* not a direction yet */
#define BUTTON 44.0   /* width and height */
#define GAP 8.0       /* around buttons */
#define EDGE 20.0     /* around the joystick */
#define TAPTIME 400   /* ms, anything longer isn't a tap */
#define SHOWTIME 3000 /* ms that buttons stay */
#define FADETIME 500  /* ms, the last part of that */
#define PRESSTIME 10  /* frames that a coin or start lasts, so that the game sees it */

typedef struct {
    SDL_FingerID id; /* 0 if not touching */
    enum {
        NOTHING,
        PRESS, /* might be a tap */
        STEER,
        TILT /* both do, until both are lifted */
    } use;
    double x, y;
    double began_x, began_y;
    Uint64 began;
} Finger;

static Finger fingers[2];

/* the joystick */
bool touch_stick_right = false;
static bool stick_shown;       /* a touchscreen is being used */
static int stick_bearing = -1; /* NORTH and so on, or -1 in the middle */

static int coin_frames, start_frames; /* left to hold them */
static Uint64 shown_until;            /* the buttons */

/* how many of the window's own units one of ours is */
static double unit(void) {
    double scale = SDL_GetWindowDisplayScale(window) / SDL_GetWindowPixelDensity(window);

    return scale > 0.0 ? scale : 1.0;
}

/* clear of cameras and round corners */
static SDL_Rect safe_area(void) {
    SDL_Rect safe;

    if (!SDL_GetWindowSafeArea(window, &safe)) {
        safe.x = safe.y = 0;
        SDL_GetWindowSize(window, &safe.w, &safe.h);
    }
    return safe;
}

/* The joystick is in the middle then, rather than at a side */
static bool is_tall(void) {
    SDL_Rect safe = safe_area();

    return safe.h >= safe.w;
}

/*-- Buttons -----------------------------------------------------------------*/
#define ICON 12  /* pixels */
#define BORDER 4 /* around the icon, with a line at the edge */
#define CELL (ICON + 2 * BORDER)
#define MAXBUTTONS 5

static void swap_sides(void);

static const struct {
    void (*press)(void);
    const char *icon[ICON];
} buttons[MAXBUTTONS] = {
    {video_mode_toggle, /* an eye */
     {"            ", "            ", "    ####    ", "  ##    ##  ", " #   ##   # ",
      "#   ####   #", "#   ####   #", " #   ##   # ", "  ##    ##  ", "    ####    ",
      "            ", "            "}},
    {video_style_toggle, /* the sun */
     {"     ##     ", " #   ##   # ", "  #      #  ", "    ####    ", "   ######   ",
      "## ###### ##", "## ###### ##", "   ######   ", "    ####    ", "  #      #  ",
      " #   ##   # ", "     ##     "}},
    {sound_toggle, /* a speaker */
     {"     #      ", "    ##    # ", "   ###  #  #", "######   # #", "######  #  #",
      "######  #  #", "######  #  #", "######  #  #", "######   # #", "   ###  #  #",
      "    ##    # ", "     #      "}},
    {swap_sides, /* arrows both ways */
     {"  #         ", " ##         ", "############", "############", " ##         ",
      "  #         ", "         #  ", "         ## ", "############", "############",
      "         ## ", "         #  "}},
    {video_fullscreen_toggle, /* corners */
     {"####    ####", "#          #", "#          #", "#          #", "            ",
      "            ", "            ", "            ", "#          #", "#          #",
      "#          #", "####    ####"}},
};

/* whether a button is of any use here */
static bool button_wanted(int number) {
    if (buttons[number].press == swap_sides) return !is_tall();
#if defined(SDL_PLATFORM_ANDROID)
    if (buttons[number].press == video_fullscreen_toggle) return false; /* always is */
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
    if (buttons[number].press == video_fullscreen_toggle) {
        /* not on an iPhone, or when installed on a phone, where it always is */
        return EM_ASM_INT({
                   if (document.fullscreenElement) return 1;
                   if (matchMedia('(display-mode: fullscreen)').matches) return 0;
                   return document.fullscreenEnabled ? 1 : 0;
               }) != 0;
    }
#endif
    return true;
}

/* They go down from the top, on the other side from the joystick. Returns whether the
 * button is there at all. */
static bool button_place(int number, SDL_FRect *place) {
    SDL_Rect safe = safe_area();
    double u = unit();
    int i, above = 0;

    if (!button_wanted(number)) return false;
    for (i = 0; i < number; i++) {
        if (button_wanted(i)) above++;
    }

    place->w = place->h = BUTTON * u;
    place->x = safe.x + (touch_stick_right ? GAP * u : safe.w - (BUTTON + GAP) * u);
    place->y = safe.y + (GAP + above * (BUTTON + GAP)) * u;
    return true;
}

/* from 0.0 to 1.0 */
static double buttons_brightness(void) {
    Uint64 now = SDL_GetTicks();

    if (now >= shown_until) return 0.0;
    return SDL_min(1.0, (double)(shown_until - now) / FADETIME);
}

/* the one at a place, or -1 */
static int find_button(double x, double y) {
    int i;
    SDL_FPoint point = {x, y};

    if (buttons_brightness() == 0.0) return -1;
    for (i = 0; i < MAXBUTTONS; i++) {
        SDL_FRect place;

        if (button_place(i, &place) && SDL_PointInRectFloat(&point, &place)) return i;
    }
    return -1;
}

static void draw_buttons(void) {
    static Uint32 pixels[CELL * CELL];
    const SDL_PixelFormatDetails *format = SDL_GetPixelFormatDetails(SDL_PIXELFORMAT_RGBA32);
    double brightness = buttons_brightness();
    double density = SDL_GetWindowPixelDensity(window);
    Uint32 off, line, on;
    int i, x, y;

    if (brightness == 0.0) return;

    off = SDL_MapRGBA(format, NULL, 0, 0, 0, 160 * brightness);
    line = SDL_MapRGBA(format, NULL, 33, 33, 222, 255 * brightness);
    on = SDL_MapRGBA(format, NULL, 222, 222, 222, 255 * brightness);

    for (i = 0; i < MAXBUTTONS; i++) {
        SDL_FRect place;

        if (!button_place(i, &place)) continue;
        for (y = 0; y < CELL; y++) {
            for (x = 0; x < CELL; x++) {
                int ix = x - BORDER, iy = y - BORDER;
                Uint32 color = off;

                if (x == 0 || y == 0 || x == CELL - 1 || y == CELL - 1) color = line;
                if (ix >= 0 && iy >= 0 && ix < ICON && iy < ICON &&
                    buttons[i].icon[iy][ix] != ' ') {
                    color = on;
                }
                pixels[y * CELL + x] = color;
            }
        }
        render_overlay(pixels, CELL, CELL, place.x * density, place.y * density, place.w * density,
                       place.h * density);
    }
}

/*-- Joystick ----------------------------------------------------------------*/
#define STICKPIXELS 192
#define BALLPIXELS 96

/* how much of a pixel is inside an edge that is this far away */
static double inside(double distance) { return SDL_clamp(distance + 0.5, 0.0, 1.0); }

/* a dark disc with a blue edge, and an arrow for each direction */
static void paint_base(Uint32 *pixels) {
    const SDL_PixelFormatDetails *format = SDL_GetPixelFormatDetails(SDL_PIXELFORMAT_RGBA32);
    double radius = STICKPIXELS / 2.0;
    int x, y;

    for (y = 0; y < STICKPIXELS; y++) {
        for (x = 0; x < STICKPIXELS; x++) {
            double dx = SDL_fabs(x + 0.5 - radius), dy = SDL_fabs(y + 0.5 - radius);
            double r = SDL_sqrt(dx * dx + dy * dy);
            double along = SDL_max(dx, dy), across = SDL_min(dx, dy);
            double edge = inside(radius - 1.0 - r) * inside(r - (radius - 6.0));
            double arrow = inside(along - 0.72 * radius) * inside(0.86 * radius - along - across);
            double blue = SDL_max(edge, arrow);

            pixels[y * STICKPIXELS + x] =
                SDL_MapRGBA(format, NULL, 33 * blue, 33 * blue, 222 * blue,
                            255 * inside(radius - 1.0 - r) * (0.35 + 0.5 * blue));
        }
    }
}

/* red, as on the original machine, and lit from the top left */
static void paint_ball(Uint32 *pixels) {
    const SDL_PixelFormatDetails *format = SDL_GetPixelFormatDetails(SDL_PIXELFORMAT_RGBA32);
    double radius = BALLPIXELS / 2.0;
    int x, y;

    for (y = 0; y < BALLPIXELS; y++) {
        for (x = 0; x < BALLPIXELS; x++) {
            double dx = (x + 0.5 - radius) / radius, dy = (y + 0.5 - radius) / radius;
            double r = SDL_sqrt(dx * dx + dy * dy);
            double dz = SDL_sqrt(SDL_max(0.0, 1.0 - r * r));
            double light = SDL_max(0.0, (-dx - dy + 1.5 * dz) / SDL_sqrt(4.25));
            double shine = 200.0 * SDL_pow(light, 20.0);

            pixels[y * BALLPIXELS + x] =
                SDL_MapRGBA(format, NULL, SDL_min(255.0, 90.0 + 165.0 * light + shine), shine,
                            shine, 225 * inside((1.0 - r) * radius - 0.5));
        }
    }
}

static Finger *stick_finger(void) {
    int i;

    for (i = 0; i < 2; i++) {
        if (fingers[i].id != 0 && fingers[i].use == STEER) return &fingers[i];
    }
    return NULL;
}

/* At the bottom, at one side or in the middle of a tall screen */
static void stick_place(double *x, double *y) {
    SDL_Rect safe = safe_area();
    double size = (BASE + EDGE) * unit();

    if (is_tall()) {
        *x = safe.x + safe.w / 2.0;
    } else {
        *x = safe.x + (touch_stick_right ? safe.w - size : size);
    }
    *y = safe.y + safe.h - size;
}

/* the credits are shown whenever there isn't a game */
static bool playing(void) { return video_credits() < 0; }

static void draw_stick(void) {
    static Uint32 base[STICKPIXELS * STICKPIXELS], ball[BALLPIXELS * BALLPIXELS];
    static bool painted = false;
    const Finger *finger = stick_finger();
    double density = SDL_GetWindowPixelDensity(window);
    double u = unit() * density;
    double x, y, dx = 0.0, dy = 0.0;

    if (!stick_shown || !playing()) return;

    if (!painted) {
        paint_base(base);
        paint_ball(ball);
        painted = true;
    }

    stick_place(&x, &y);
    if (finger != NULL) {
        double distance, most = TRAVEL * unit();

        dx = finger->x - x;
        dy = finger->y - y;
        distance = SDL_sqrt(dx * dx + dy * dy);
        if (distance > most) {
            dx *= most / distance;
            dy *= most / distance;
        }
    }
    x *= density;
    y *= density;
    render_overlay(base, STICKPIXELS, STICKPIXELS, x - BASE * u, y - BASE * u, 2.0 * BASE * u,
                   2.0 * BASE * u);
    x += dx * density;
    y += dy * density;
    render_overlay(ball, BALLPIXELS, BALLPIXELS, x - BALL * u, y - BALL * u, 2.0 * BALL * u,
                   2.0 * BALL * u);
}

static void stick_center(void) {
    stick_bearing = -1;
    input_let_go();
}

/* even if it is hidden, as touching it brings it back */
static bool on_stick(double x, double y) {
    double stick_x, stick_y;

    stick_place(&stick_x, &stick_y);
    x -= stick_x;
    y -= stick_y;
    return playing() && SDL_sqrt(x * x + y * y) < REACH * unit();
}

static void stick_motion(const Finger *finger) {
    double x, y, dx, dy, distance, ax, ay;
    int bearing;

    stick_place(&x, &y);
    dx = finger->x - x;
    dy = finger->y - y;
    distance = SDL_sqrt(dx * dx + dy * dy);
    ax = SDL_fabs(dx);
    ay = SDL_fabs(dy);

    if (distance < MIDDLE * unit()) {
        if (stick_bearing != -1) stick_center();
        return;
    }

    /* near a diagonal it stays as it was, rather than flicker */
    if (stick_bearing == EAST || stick_bearing == WEST) ax *= 1.2;
    if (stick_bearing == NORTH || stick_bearing == SOUTH) ay *= 1.2;
    if (ax > ay) {
        bearing = dx > 0.0 ? EAST : WEST;
    } else {
        bearing = dy > 0.0 ? SOUTH : NORTH;
    }

    if (bearing != stick_bearing) {
        stick_bearing = bearing;
        input_steer(bearing);
    }
}

/* for left and right hands */
static void swap_sides(void) {
    Finger *finger = stick_finger();

    /* it can't follow to the other side */
    if (finger != NULL) finger->use = NOTHING;
    stick_center();
    touch_stick_right = !touch_stick_right;
    video_save_settings();
}

/*-- Fingers -----------------------------------------------------------------*/
static void tap(double x, double y) {
    int button = find_button(x, y);

    if (button >= 0) {
        buttons[button].press();
    } else {
        int credits = video_credits();

        if (credits == 0) coin_frames = PRESSTIME;
        if (credits > 0) start_frames = PRESSTIME;
    }
    shown_until = SDL_GetTicks() + SHOWTIME;
}

static Finger *find_finger(SDL_FingerID id) {
    int i;

    for (i = 0; i < 2; i++) {
        if (fingers[i].id == id) return &fingers[i];
    }
    return NULL;
}

static void finger_down(SDL_FingerID id, double x, double y) {
    Finger *finger = find_finger(0);
    Finger *other;
    int other_use;

    if (finger == NULL) return; /* a third */
    other = finger == &fingers[0] ? &fingers[1] : &fingers[0];
    other_use = other->id != 0 ? (int)other->use : NOTHING;

    finger->id = id;
    finger->x = finger->began_x = x;
    finger->y = finger->began_y = y;
    finger->began = SDL_GetTicks();

    if (on_stick(x, y) && other_use != STEER) {
        finger->use = STEER;
        stick_motion(finger);
    } else if (other_use == NOTHING || other_use == STEER || find_button(x, y) >= 0) {
        finger->use = PRESS;
    } else {
        finger->use = other->use = TILT;
    }
    stick_shown = true;
}

static void finger_motion(Finger *finger, double x, double y) {
    double dx = x - finger->x, dy = y - finger->y;

    finger->x = x;
    finger->y = y;
    if (finger->use == STEER) stick_motion(finger);
    if (finger->use == TILT && fingers[0].id != 0 && fingers[1].id != 0) {
        /* like the mouse, when both move together */
        video_mouse_rot(dx / 2.0 / unit(), dy / 2.0 / unit());
    }
}

static void finger_up(Finger *finger, bool canceled) {
    double dx = finger->x - finger->began_x, dy = finger->y - finger->began_y;
    bool still = SDL_sqrt(dx * dx + dy * dy) < MIDDLE * unit();
    bool quick = SDL_GetTicks() - finger->began < TAPTIME;

    finger->id = 0;
    if (finger->use == STEER) stick_center();
    if (finger->use == TILT) {
        if (fingers[0].id == 0 && fingers[1].id == 0) video_save_settings();
    } else if (finger->use == PRESS && quick && still && !canceled) {
        tap(finger->began_x, finger->began_y);
    }
}

void touch_event(const SDL_TouchFingerEvent *event) {
    Finger *finger = find_finger(event->fingerID);
    double x, y;
    int w, h;

    /* Touchpads are for the pointer, and a mouse can be sent as a finger too */
    if (event->touchID == SDL_MOUSE_TOUCHID ||
        SDL_GetTouchDeviceType(event->touchID) != SDL_TOUCH_DEVICE_DIRECT) {
        return;
    }

    SDL_GetWindowSize(window, &w, &h);
    x = event->x * w;
    y = event->y * h;

    if (event->type == SDL_EVENT_FINGER_DOWN) {
        if (finger == NULL) finger_down(event->fingerID, x, y);
    } else if (finger != NULL) {
        if (event->type == SDL_EVENT_FINGER_MOTION) {
            finger_motion(finger, x, y);
        } else {
            finger_up(finger, event->type == SDL_EVENT_FINGER_CANCELED);
        }
    }
}

void touch_init(void) {
    /* otherwise fingers also come as a mouse, which tilts the maze */
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
}

void touch_frame(void) {
    if (coin_frames > 0) input_coin(--coin_frames > 0);
    if (start_frames > 0) input_start(--start_frames > 0);
}

void touch_hide(void) { stick_shown = false; }

void touch_draw(void) {
    draw_stick();
    draw_buttons();
}
