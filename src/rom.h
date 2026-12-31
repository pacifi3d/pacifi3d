/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

#ifndef _ROM_H
#define _ROM_H

#define DEFAULT_GAME "puckman"
/* every game that load_game knows, in two lines */
#define GAMES_1 "puckman, puckmana, puckmanf, pacman, pacmanf, puckmod, pacmod,"
#define GAMES_2 "hangly, hangly2, hangly3, newpuckx"

/* shows an error and quits if it can't be played */
void load_game(const char *name);

/* The first game that rom_home has all ROMs for, whatever the zips are called.
 * False if there is none. */
bool load_any_game(void);

/* the folder that players are told to put ROMs in */
const char *rom_home(void);

#endif /* _ROM_H */
