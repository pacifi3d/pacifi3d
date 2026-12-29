/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

#ifndef _ROM_H
#define _ROM_H


#define DEFAULT_GAME "puckman"
/* every game that load_game knows, in two lines */
#define GAMES_1 "puckman, puckmana, puckmanf, pacman, pacmanf, puckmod, pacmod,"
#define GAMES_2 "hangly, hangly2, hangly3, newpuckx"

void    load_game(const char *name);

#endif /* _ROM_H */
