/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

#ifndef _CHOOSE_H
#define _CHOOSE_H

#include <SDL3/SDL.h>

/* Loads the game from the app's own folder. The first time it asks for the ROMs
 * and copies them there. False if the player would rather quit. */
bool android_load_game(void);

#endif /* _CHOOSE_H */
