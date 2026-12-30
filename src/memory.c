/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/************************
*** Z80 CPU Interface ***
************************/

//-- Include Files ----------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>

#include "jgz80/z80.h"
#include "pacifi3d.h"

//-- Variables --------------------------------------------------------------
Uint8 memory[0x10000];
Uint8 soundprom[0x200];

/* video hardware */
const Uint8 *const tile_numbers = &memory[0x4000];
const Uint8 *const tile_colors = &memory[0x4400];
const Uint8 *const sprite_shapes = &memory[0x4ff0];
const Uint8 *const sprite_positions = &memory[0x5060];
bool tile_changed[TILE_PLACES];

typedef Uint8 (*readhandler)(int Addr);
typedef void (*writehandler)(int Addr, Uint8 Value);

static readhandler readmem[0x10000];
static writehandler writemem[0x10000];

/* read functions */
static Uint8 memory_r(int Addr);
/* write functions */
static void memory_w(int Addr, Uint8 Value);
static void ignore_w(int Addr, Uint8 Value);
static void tile_w(int Addr, Uint8 Value);
static void sound_enable_w(int Addr, Uint8 Value);
static void sound_w(int Addr, Uint8 Value);

//---------------------------------------------------------------------------
void memory_init(void) {
    int i;
    /* init memory space */
    for (i = 0; i < 0x10000; i++) {
        memory[i] = 0;
        readmem[i] = memory_r;
        writemem[i] = memory_w;
    }

    /* inputs */
    for (i = 0x0000; i <= 0x003f; i++) {
        readmem[i + 0x5000] = input_port_0_r;
        readmem[i + 0x5040] = input_port_1_r;
        readmem[i + 0x5080] = input_port_2_r;
        readmem[i + 0x50c0] = input_port_3_r;
    }

    /* video hardware */
    for (i = 0; i < 2 * TILE_PLACES; i++) {
        writemem[0x4000 + i] = tile_w;
        writemem[0xc000 + i] = tile_w; /* the same memory */
    }

    /* sound hardware */
    writemem[0x5001] = sound_enable_w;
    for (i = 0x5040; i <= 0x505f; i++) {
        writemem[i] = sound_w;
    }

    /* other */
    writemem[0x5002] = ignore_w;
    writemem[0xffff] = ignore_w;
}

/* Memory read Functions */
static Uint8 memory_r(int Addr) { return memory[Addr]; }

/* Memory Write Functions */
static void ignore_w(int Addr, Uint8 Value) { return; }

static void memory_w(int Addr, Uint8 Value) { memory[(int)Addr] = Value; }

/* The number of the tile in each place is followed by the color of each. Keep
 * track of which places need drawing again. */
static void tile_w(int Addr, Uint8 Value) {
    int offset = Addr % (2 * TILE_PLACES);
    Uint8 *old = &memory[0x4000 + offset];

    if (*old == Value) return;
    *old = Value;
    tile_changed[offset % TILE_PLACES] = true;
}

static void sound_enable_w(int Addr, Uint8 Value) { sound_enable(Value & 1); }

static void sound_w(int Addr, Uint8 Value) {
    Addr = (Addr - 0x5040) & 0x1f;
    sound_register(Addr, Value);
}

/* What the Z80 calls */
static uint8_t cpu_read(void *unused, uint16_t addr) { return readmem[addr](addr); }

static void cpu_write(void *unused, uint16_t addr, uint8_t value) { writemem[addr](addr, value); }

/* only the lower half of a port's address is used */
static uint8_t cpu_in(z80 *cpu, uint16_t port) {
    fprintf(stderr, "Unhandled port read address=0x%04x\n", port & 0xff);
    return 0xff;
}

static void cpu_out(z80 *cpu, uint16_t port, uint8_t value) {
    port &= 0xff;
    if (port == 0) {
        set_interrupt_vector(value);
    } else {
        fprintf(stderr, "Unhandled port write address=0x%04x data=0x%02x\n", port, value);
    }
}

void memory_connect(z80 *cpu) {
    cpu->read_byte = cpu_read;
    cpu->write_byte = cpu_write;
    cpu->port_in = cpu_in;
    cpu->port_out = cpu_out;
}
