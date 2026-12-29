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

typedef struct {
    int style;           /* render_style_type */
    int view;            /* enum views */
    bool fullscreen;
    float tilt, turn;    /* of the maze, in degrees */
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
