/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/**************************************
****   INPUT.C  -  Input devices   ****
**************************************/

/*-- Include Files ---------------------------------------------------------*/
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include "pacifi3d.h"
#include "touch.h"

/* Joystick definitions */
#define NUMPADS 2
#define AXISTHRESHOLD 8000 /* of 32767, how far to push a stick */
#define TILTSPEED 5.0      /* of a stick, as far as this much of a mouse each frame */
#define JOYSTART 8         /* buttons on joysticks which are */
#define JOYCOIN 9          /* not recognised as gamepads */

/*--------------------------------------------------------------------------*/
#define P1UP 0x00000001
#define P1LEFT 0x00000002
#define P1RIGHT 0x00000004
#define P1DOWN 0x00000008

#define P1MOTION (P1UP | P1LEFT | P1RIGHT | P1DOWN)

#define COIN1 0x00000020
#define COIN2 0x00000040
#define SERVICE 0x00000080

#define P2UP 0x00000100
#define P2LEFT 0x00000200
#define P2RIGHT 0x00000400
#define P2DOWN 0x00000800

#define P2MOTION (P2UP | P2LEFT | P2RIGHT | P2DOWN)

#define P1START 0x00002000
#define P2START 0x00004000

#define PLAYERMOTION (P1MOTION | P2MOTION)

#define SPECIAL 0x01000000

/*--------------------------------------------------------------------------*/
static Uint32 keys = (Uint32)-1;
static Uint32 keyup[SDL_SCANCODE_COUNT];
static Uint32 keydown[SDL_SCANCODE_COUNT];

/* One pad per player. Gamepads have a known layout, anything else is used as a
 * plain joystick. */
typedef struct {
    SDL_JoystickID id; /* 0 if not connected */
    SDL_Gamepad *gamepad;
    SDL_Joystick *joystick;
    Uint32 buttons;              /* directions held on the d-pad */
    Uint32 stick;                /* directions held on the stick */
    Uint32 turned[P1MOTION + 1]; /* what each held direction means in the maze */
} Pad;

static Pad pads[NUMPADS];

static const Uint32 padstart[NUMPADS] = {P1START, P2START};
static const Uint32 padcoin[NUMPADS] = {COIN1, COIN2};

static Uint32 turnkey[4][9];

static Uint32 direction = 0;

static Uint32 steered = 0; /* the direction held by a touchscreen */

arcade_settings arcade = {COINS_1, LIVES_3, BONUS_10000, NORMAL};

/*--------------------------------------------------------------------------*/
void input_init(void) {
    int i;

    touch_init();

    /* Player 1 */
    keyup[SDL_SCANCODE_UP] = P1UP;
    keyup[SDL_SCANCODE_DOWN] = P1DOWN;
    keyup[SDL_SCANCODE_LEFT] = P1LEFT;
    keyup[SDL_SCANCODE_RIGHT] = P1RIGHT;
    keyup[SDL_SCANCODE_1] = P1START;
    keyup[SDL_SCANCODE_5] = COIN1;
    keyup[SDL_SCANCODE_9] = SERVICE;

    /* Player 2 */
    keyup[SDL_SCANCODE_R] = P2UP;
    keyup[SDL_SCANCODE_F] = P2DOWN;
    keyup[SDL_SCANCODE_D] = P2LEFT;
    keyup[SDL_SCANCODE_G] = P2RIGHT;
    keyup[SDL_SCANCODE_2] = P2START;
    keyup[SDL_SCANCODE_6] = COIN2;

    /* Special */
    keyup[SDL_SCANCODE_F1] = SPECIAL;
    keyup[SDL_SCANCODE_F7] = SPECIAL;
    keyup[SDL_SCANCODE_F2] = SPECIAL;
    keyup[SDL_SCANCODE_F8] = SPECIAL;
    keyup[SDL_SCANCODE_F3] = SPECIAL;
    keyup[SDL_SCANCODE_F9] = SPECIAL;
    keyup[SDL_SCANCODE_F4] = SPECIAL;
    keyup[SDL_SCANCODE_F10] = SPECIAL;
    keyup[SDL_SCANCODE_F5] = SPECIAL;
    keyup[SDL_SCANCODE_F11] = SPECIAL;
    keyup[SDL_SCANCODE_F6] = SPECIAL;
    keyup[SDL_SCANCODE_F12] = SPECIAL;

    keyup[SDL_SCANCODE_ESCAPE] = SPECIAL;

    /* set key down mask */
    for (i = 0; i < SDL_SCANCODE_COUNT; i++) {
        keydown[i] = ~keyup[i];
    }

    /* turn keys */
    turnkey[NORTH][0] = turnkey[EAST][0] = turnkey[SOUTH][0] = turnkey[WEST][0] = 0;
    /* North */
    turnkey[NORTH][P1UP] = P1UP;
    turnkey[NORTH][P1LEFT] = P1LEFT;
    turnkey[NORTH][P1RIGHT] = P1RIGHT;
    turnkey[NORTH][P1DOWN] = P1DOWN;

    /* East */
    turnkey[EAST][P1UP] = P1RIGHT;
    turnkey[EAST][P1LEFT] = P1UP;
    turnkey[EAST][P1RIGHT] = P1DOWN;
    turnkey[EAST][P1DOWN] = P1LEFT;

    /* South */
    turnkey[SOUTH][P1UP] = P1DOWN;
    turnkey[SOUTH][P1LEFT] = P1RIGHT;
    turnkey[SOUTH][P1RIGHT] = P1LEFT;
    turnkey[SOUTH][P1DOWN] = P1UP;

    /* West */
    turnkey[WEST][P1UP] = P1LEFT;
    turnkey[WEST][P1LEFT] = P1DOWN;
    turnkey[WEST][P1RIGHT] = P1UP;
    turnkey[WEST][P1DOWN] = P1RIGHT;
}

static void padClose(Pad *pad);

void input_shutdown(void) {
    int i;

    for (i = 0; i < NUMPADS; i++) {
        padClose(&pads[i]);
    }
}

void input_direction(int bearing) { direction = bearing; }

static void specialKey(SDL_Scancode key) {
    switch (key) {
        case SDL_SCANCODE_F1:
            video_mode_toggle();
            break;
        case SDL_SCANCODE_F11:
            video_fullscreen_toggle();
            break;
        case SDL_SCANCODE_F2:
            pacman_reset();
            break;
        case SDL_SCANCODE_F3:
            sound_toggle();
            break;
        case SDL_SCANCODE_F4:
            video_style_toggle();
            break;
        case SDL_SCANCODE_F5:
            video_inc_tile();
            break;
        case SDL_SCANCODE_F6:
            video_dec_tile();
            break;
        case SDL_SCANCODE_F12:
            video_save_snapshot();
            break;
        case SDL_SCANCODE_ESCAPE:
            video_leave_fullscreen();
            break;
        default:
            break;
    }
}

/* press or release keys */
static void padKeys(Uint32 mask, bool down) {
    if (down)
        keys &= ~mask;
    else
        keys |= mask;
}

void input_let_go(void) {
    padKeys(steered, false);
    steered = 0;
}

/* something else is used to steer */
static void leaveTouch(void) {
    input_let_go();
    touch_hide();
}

static void keyDown(SDL_Scancode key) {
    Uint32 val = ~keydown[key];
    /* process special keys */
    if (val & SPECIAL) {
        specialKey(key);

        /* process direction keys */
    } else if (val & P1MOTION) {
        leaveTouch();
        val = turnkey[direction][val];
        keyup[key] = val;
        keys &= ~val;
    } else if (val & P2MOTION) {
        val = turnkey[direction][val >> 8] << 8;
        keyup[key] = val;
        keys &= ~val;
        /* process other keys */
    } else {
        keys &= keydown[key];
    }
}

static void keyUp(SDL_Scancode key) { keys |= keyup[key]; }

static Pad *padFind(SDL_JoystickID id) {
    int i;

    for (i = 0; i < NUMPADS; i++) {
        if (id != 0 && pads[i].id == id) return &pads[i];
    }
    return NULL;
}

/* player 1's start button */
void input_start(bool down) { padKeys(P1START, down); }
void input_coin(bool down) { padKeys(COIN1, down); }

void input_steer(int bearing) {
    static const Uint32 bits[4] = {P1UP, P1RIGHT, P1DOWN, P1LEFT};

    input_let_go();
    steered = turnkey[direction][bits[bearing]];
    padKeys(steered, true);
}

/* The maze directions being pressed. Two held directions can mean the same one,
 * if Pac-Man turned after the first was pressed. */
static Uint32 padTurned(const Pad *pad) {
    Uint32 held = pad->buttons | pad->stick;
    Uint32 result = 0;
    Uint32 dir;

    for (dir = 1; dir <= P1MOTION; dir <<= 1) {
        if (held & dir) result |= pad->turned[dir];
    }
    return result;
}

/* Set the directions held. These are player 1's, player 2's are 8 bits up.
 * Like the keyboard, a direction is turned to suit the view when it is first
 * pressed and then keeps its meaning until it is released. */
static void padMotion(Pad *pad, Uint32 buttons, Uint32 stick) {
    int shift = 8 * (int)(pad - pads);
    Uint32 held = pad->buttons | pad->stick;
    Uint32 before = padTurned(pad);
    Uint32 after;
    Uint32 dir;

    for (dir = 1; dir <= P1MOTION; dir <<= 1) {
        if ((buttons | stick) & ~held & dir) pad->turned[dir] = turnkey[direction][dir];
    }
    pad->buttons = buttons;
    pad->stick = stick;
    after = padTurned(pad);

    padKeys((before & ~after) << shift, false);
    if (shift == 0 && (after & ~before)) leaveTouch();
    padKeys(after << shift, true);
}

/* let go of everything */
static void padRelease(Pad *pad) {
    padMotion(pad, 0, 0);
    padKeys(padstart[pad - pads] | padcoin[pad - pads], false);
}

static void padAxis(Pad *pad, bool vertical, int value) {
    Uint32 low = vertical ? P1UP : P1LEFT;
    Uint32 high = vertical ? P1DOWN : P1RIGHT;
    Uint32 stick = pad->stick & ~(low | high);

    if (value < -AXISTHRESHOLD) stick |= low;
    if (value > AXISTHRESHOLD) stick |= high;
    padMotion(pad, pad->buttons, stick);
}

static void padButton(Pad *pad, int button, bool down) {
    Uint32 dir = 0;

    switch (button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            dir = P1UP;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            dir = P1DOWN;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            dir = P1LEFT;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            dir = P1RIGHT;
            break;
        case SDL_GAMEPAD_BUTTON_START:
            padKeys(padstart[pad - pads], down);
            break;
        case SDL_GAMEPAD_BUTTON_BACK:
            padKeys(padcoin[pad - pads], down);
            break;
        /* B, X and Y where an Xbox gamepad has them, whatever they are called */
        case SDL_GAMEPAD_BUTTON_EAST:
            if (down) sound_toggle();
            break;
        case SDL_GAMEPAD_BUTTON_WEST:
            if (down) video_style_toggle();
            break;
        case SDL_GAMEPAD_BUTTON_NORTH:
            if (down) video_mode_toggle();
            break;
        default:
            break;
    }
    if (dir) {
        padMotion(pad, down ? pad->buttons | dir : pad->buttons & ~dir, pad->stick);
    }
}

/* slow near the middle, so that small changes are easy */
static double tiltSpeed(Pad *pad, SDL_GamepadAxis axis) {
    double value = SDL_GetGamepadAxis(pad->gamepad, axis);
    double amount = (SDL_fabs(value) - AXISTHRESHOLD) / (SDL_JOYSTICK_AXIS_MAX - AXISTHRESHOLD);

    if (amount <= 0.0) return 0.0;
    amount = SDL_min(amount, 1.0);
    return (value < 0.0 ? -TILTSPEED : TILTSPEED) * amount * amount;
}

/* The right stick is like dragging with the mouse, for as long as it is held */
static void padTilt(void) {
    int i;

    for (i = 0; i < NUMPADS; i++) {
        if (pads[i].gamepad == NULL) continue;
        video_mouse_rot(tiltSpeed(&pads[i], SDL_GAMEPAD_AXIS_RIGHTX),
                        tiltSpeed(&pads[i], SDL_GAMEPAD_AXIS_RIGHTY));
    }
}

static void joyButton(Pad *pad, int button, bool down) {
    if (button == JOYSTART) padKeys(padstart[pad - pads], down);
    if (button == JOYCOIN) padKeys(padcoin[pad - pads], down);
}

static void joyHat(Pad *pad, Uint8 value) {
    Uint32 buttons = 0;

    if (value & SDL_HAT_UP) buttons |= P1UP;
    if (value & SDL_HAT_DOWN) buttons |= P1DOWN;
    if (value & SDL_HAT_LEFT) buttons |= P1LEFT;
    if (value & SDL_HAT_RIGHT) buttons |= P1RIGHT;
    padMotion(pad, buttons, pad->stick);
}

#ifdef SDL_PLATFORM_ANDROID
static bool padHasStick(const Pad *pad) {
    if (pad->gamepad != NULL) return SDL_GamepadHasAxis(pad->gamepad, SDL_GAMEPAD_AXIS_LEFTX);
    return pad->joystick != NULL && SDL_GetNumJoystickAxes(pad->joystick) > 0;
}

/* Here anything with arrow keys counts as a gamepad, even a keyboard. Those only
 * get to be player 1 while there is no real gamepad. */
static void padRealFirst(void) {
    Pad other;

    if (padHasStick(&pads[0]) || !padHasStick(&pads[1])) return;

    padRelease(&pads[0]);
    padRelease(&pads[1]);
    other = pads[0];
    pads[0] = pads[1];
    pads[1] = other;
}
#endif

/* called for each pad present at startup, and whenever one is plugged in */
static void padOpen(SDL_JoystickID id) {
    Pad *pad = NULL;
    int i;

    if (padFind(id) != NULL) return;

#ifdef SDL_PLATFORM_ANDROID
    /* make room for a real one, by letting go of the last which isn't */
    if (pads[0].id != 0 && pads[1].id != 0 && !padHasStick(&pads[1])) padClose(&pads[1]);
#endif

    for (i = NUMPADS - 1; i >= 0; i--) {
        if (pads[i].id == 0) pad = &pads[i];
    }
    if (pad == NULL) return;

    if (SDL_IsGamepad(id))
        pad->gamepad = SDL_OpenGamepad(id);
    else
        pad->joystick = SDL_OpenJoystick(id);

    if (pad->gamepad != NULL || pad->joystick != NULL) {
        pad->id = id;
        printf(
            "Player %d: %s\n", (int)(pad - pads) + 1,
            pad->gamepad ? SDL_GetGamepadName(pad->gamepad) : SDL_GetJoystickName(pad->joystick));
#ifdef SDL_PLATFORM_ANDROID
        padRealFirst();
#endif
    }
}

static void padClose(Pad *pad) {
    if (pad->id == 0) return;

    padRelease(pad);

    if (pad->gamepad != NULL) SDL_CloseGamepad(pad->gamepad);
    if (pad->joystick != NULL) SDL_CloseJoystick(pad->joystick);
    pad->gamepad = NULL;
    pad->joystick = NULL;
    pad->id = 0;
}

static bool dragging = false;

/* While dragging the pointer is hidden and held in place, and SDL puts it back
 * where it was afterwards. If that isn't possible dragging still works. */
static void mouseGrab(bool grab) {
    if (dragging && !grab) video_save_settings();
    dragging = grab;
#ifndef SDL_PLATFORM_EMSCRIPTEN /* browsers put a message over the game */
    SDL_SetWindowRelativeMouseMode(window, grab);
#endif
}

static void mouseMotion(double xrel, double yrel) {
    if (dragging) {
        video_mouse_rot(xrel, yrel);
    }
}

void processEvents(void) {
    SDL_Event event;
    Pad *pad;

    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_EVENT_KEY_DOWN:
                if (event.key.repeat) break;
#ifdef SDL_PLATFORM_ANDROID
                if (event.key.scancode == SDL_SCANCODE_AC_BACK) {
                    /* Leave the game paused. Otherwise it would end, and this is
                     * easily done by accident. */
                    SDL_MinimizeWindow(window);
                    break;
                }
#endif
                if ((event.key.mod & SDL_KMOD_ALT) && event.key.scancode == SDL_SCANCODE_F4) {
                    /* before F4 can change the lighting */
                    pacman_quit();
                } else if ((event.key.mod & SDL_KMOD_ALT) &&
                           (event.key.scancode == SDL_SCANCODE_RETURN ||
                            event.key.scancode == SDL_SCANCODE_KP_ENTER)) {
                    video_fullscreen_toggle();
                } else {
                    keyDown(event.key.scancode);
                }
                break;
            case SDL_EVENT_KEY_UP:
                keyUp(event.key.scancode);
                break;

            case SDL_EVENT_JOYSTICK_ADDED:
                padOpen(event.jdevice.which);
                break;
            case SDL_EVENT_JOYSTICK_REMOVED:
                if ((pad = padFind(event.jdevice.which))) padClose(pad);
                break;

            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                if ((pad = padFind(event.gbutton.which))) {
                    padButton(pad, event.gbutton.button, event.gbutton.down);
                }
                break;
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if ((pad = padFind(event.gaxis.which)) &&
                    event.gaxis.axis <= SDL_GAMEPAD_AXIS_LEFTY) {
                    padAxis(pad, event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY, event.gaxis.value);
                }
                break;

            /* gamepads send these too, so only use them for plain joysticks */
            case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
            case SDL_EVENT_JOYSTICK_BUTTON_UP:
                if ((pad = padFind(event.jbutton.which)) && pad->joystick) {
                    joyButton(pad, event.jbutton.button, event.jbutton.down);
                }
                break;
            case SDL_EVENT_JOYSTICK_AXIS_MOTION:
                if ((pad = padFind(event.jaxis.which)) && pad->joystick && event.jaxis.axis <= 1) {
                    padAxis(pad, event.jaxis.axis == 1, event.jaxis.value);
                }
                break;
            case SDL_EVENT_JOYSTICK_HAT_MOTION:
                if ((pad = padFind(event.jhat.which)) && pad->joystick && event.jhat.hat == 0) {
                    joyHat(pad, event.jhat.value);
                }
                break;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                mouseGrab(true);
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                mouseGrab(false);
                break;
            case SDL_EVENT_MOUSE_MOTION:
                mouseMotion(event.motion.xrel, event.motion.yrel);
                break;

            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                touch_event(&event.tfinger);
                break;

            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                video_resize(event.window.data1, event.window.data2);
                break;

            case SDL_EVENT_WINDOW_MAXIMIZED:
                video_maximized();
                break;

            case SDL_EVENT_QUIT:
                pacman_quit();
                break;

            default:
                break;
        }
    }
    padTilt();
    touch_frame();
}

/*--------------------------------------------------------------------------*/
Uint8 input_port_0_r(int Addr) { return keys & 0xff; }

/*--------------------------------------------------------------------------*/
Uint8 input_port_1_r(int Addr) { return (keys >> 8) & 0xff; }

/*--------------------------------------------------------------------------*/
/* the last bit chooses the ghosts' usual names */
Uint8 input_port_2_r(int Addr) {
    return arcade.coins | (arcade.lives << 2) | (arcade.bonus << 4) | (arcade.difficulty << 6) |
           0x80;
}

/*--------------------------------------------------------------------------*/
Uint8 input_port_3_r(int Addr) { return 0xff; }
