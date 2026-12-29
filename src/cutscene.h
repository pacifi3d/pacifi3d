/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * cutscene.h
 *
 * Starts a game and goes straight to one of the scenes between levels, for
 * working on how they look.
 */

#ifndef CUTSCENE_H
#define CUTSCENE_H

#include <SDL3/SDL.h>

/* scene is 1 to 3, returns false for anything else */
bool cutscene_choose(const char *scene);

/* Call once a frame. Returns true while on the way to the scene, when there is
 * nothing worth showing. */
bool cutscene_skip(void);

#endif /* CUTSCENE_H */
