/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/************************
*** Z80 CPU Interface ***
***    Header File    ***
************************/

#ifndef	MEMORY_H
#define MEMORY_H

#include <SDL3/SDL.h>

void memory_init(void);

#define TILE_PLACES     0x400

extern Uint8		memory[0x10000];
extern Uint8            soundprom[0x200];
extern const Uint8 *const tile_numbers;
extern const Uint8 *const tile_colors;
extern const Uint8 *const sprite_shapes;
extern const Uint8 *const sprite_positions;
extern bool             tile_changed[TILE_PLACES];     /* since last drawn */

/* give the Z80 its memory and ports */
struct z80;
void memory_connect(struct z80 *cpu);

#endif /* MEMORY_H */

