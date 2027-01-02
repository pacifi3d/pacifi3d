/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/**************************************
****   INPUT.H  -  Input devices   ****
****         Header File           ****
**************************************/

#ifndef INPUT_H
#define INPUT_H

#include <SDL3/SDL.h>

#include "settings.h"

enum { NORTH, EAST, SOUTH, WEST };

/* the usual switches of a real machine, unless changed by the player */
extern arcade_settings arcade;

/*-- input.c functions -----------------------------------------------------*/
void input_init(void);
void input_shutdown(void);

void processEvents(void);
void input_direction(int);
void input_start(bool down);
void input_coin(bool down);
/* Hold the joystick towards NORTH and so on, as seen by the player, or let it go */
void input_steer(int bearing);
void input_let_go(void);

Uint8 input_port_0_r(int Addr);
Uint8 input_port_1_r(int Addr);
Uint8 input_port_2_r(int Addr);
Uint8 input_port_3_r(int Addr);

#endif /* INPUT_H */
