/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * touch.h
 *
 * Playing with a touchscreen
 */

#ifndef TOUCH_H
#define TOUCH_H

#include <SDL3/SDL.h>

/* the side of the joystick, which is a setting */
extern bool touch_stick_right;

void touch_init(void);
void touch_event(const SDL_TouchFingerEvent *event);
void touch_frame(void); /* after the events of each frame */
/* until the next touch, as something else is used to play */
void touch_hide(void);
void touch_draw(void); /* on top of everything else */

#endif /* TOUCH_H */
