/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * settings.h
 *
 * Choices remembered between games, in a small text file in the player's own
 * folder.
 */

#ifndef SETTINGS_H
#define SETTINGS_H

#include <SDL3/SDL.h>

/* Switches on the arcade board. The values are what the game reads. */
enum { COINS_FREE, COINS_1, COINS_HALF, COINS_2, MAX_COINS }; /* for a credit */
enum { LIVES_1, LIVES_2, LIVES_3, LIVES_5, MAX_LIVES };
enum { BONUS_10000, BONUS_15000, BONUS_20000, BONUS_NONE, MAX_BONUS };
enum { HARD, NORMAL, MAX_DIFFICULTY };

typedef struct {
    int coins;
    int lives;
    int bonus; /* score for an extra life */
    int difficulty;
} arcade_settings;

typedef struct {
    int style; /* render_style_type */
    int view;  /* enum views */
    bool fullscreen;
    double tilt, turn;   /* of the maze, in degrees */
    bool joystick_right; /* the one for touchscreens */
    arcade_settings arcade;
} settings;

/* names used in the file, so don't change these */
extern const char *const style_names[];
extern const char *const view_names[];

/* Reads the file into s. Anything missing or not understood is left alone, so
 * fill s with the defaults first. */
void settings_load(settings *s);

/* Writes the file, if anything has changed since it was last read or written */
void settings_save(const settings *s);

#endif /* SETTINGS_H */
