/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * wsg.c
 *
 * Pac-Man's sound chip, Namco's waveform sound generator
 *
 * It has three voices, which each play one of eight waveforms over and over. A
 * voice has a 20 bit counter. 96000 times a second its frequency is added on,
 * and the top 5 bits choose which of the waveform's 32 samples to play.
 *
 * All of the registers are 4 bits, and bigger numbers have the low part first:
 *
 *   00-04 counter 1      05 waveform 1
 *   06-09 counter 2      0a waveform 2
 *   0b-0e counter 3      0f waveform 3
 *   10-14 frequency 1    15 volume 1
 *   16-19 frequency 2    1a volume 2
 *   1b-1e frequency 3    1f volume 3
 *
 * Voices 2 and 3 have no register for the lowest 4 bits, which are always 0.
 */

#include "wsg.h"

#define VOICES 3
#define WAVELENGTH 32
#define COUNTERBITS 20
#define COUNTERMASK ((1u << COUNTERBITS) - 1)
#define WAVESHIFT 15              /* leaves the top 5 bits of the counter */

#define CHIPRATE 96000            /* the Z80's 3.072MHz clock / 32 */
#define STEPS (CHIPRATE / WSG_RATE)

/* Waveforms go from 0 to 15, so are 8 at most from the middle, and volumes go
 * up to 15. This makes all the voices together just fit in a sample. */
#define MIDDLE 8
#define LOUDNESS (32767 / (VOICES * MIDDLE * 15))

typedef struct {
    Uint32 counter;
    Uint32 frequency;
    int waveform;
    int volume;
} Voice;

static Voice voices[VOICES];
static bool enabled;
static const Uint8 *waveforms;


void wsg_init(const Uint8 *waves) {
    waveforms = waves;
    enabled = false;
    SDL_zeroa(voices);
}


void wsg_enable(bool on) {
    enabled = on;
}


/* change 4 of the bits in a number */
static void set_nibble(Uint32 *number, int nibble, Uint8 value) {
    int shift = 4 * nibble;

    *number = (*number & ~(0xfu << shift)) | ((Uint32)value << shift);
}


void wsg_write(int reg, Uint8 value) {
    bool second_half = reg >= 0x10;
    int place = reg & 0x0f;
    /* the first voice has registers 0 to 5 of each half, others have 5 each */
    int v = place < 6 ? 0 : (place - 1) / 5;
    Voice *voice = &voices[v];

    value &= 0x0f;
    if (place == 5 * v + 5) {
        if (second_half) voice->volume = value;
        else             voice->waveform = value & 7;
    } else {
        set_nibble(second_half ? &voice->frequency : &voice->counter,
                   place - 5 * v, value);
    }
}


void wsg_generate(Sint16 *samples, int count) {
    int i, step, v;

    for (i = 0; i < count; i++) {
        int total = 0;

        if (enabled) {
            for (v = 0; v < VOICES; v++) {
                Voice *voice = &voices[v];
                const Uint8 *wave = waveforms + voice->waveform * WAVELENGTH;

                /* A stopped voice holds one level. That can't be heard, but
                 * would click as it came and went. */
                if (voice->frequency == 0) continue;

                for (step = 0; step < STEPS; step++) {
                    voice->counter = (voice->counter + voice->frequency) & COUNTERMASK;
                    total += ((wave[voice->counter >> WAVESHIFT] & 0x0f) - MIDDLE) * voice->volume;
                }
            }
        }
        samples[i] = total * LOUDNESS / STEPS;
    }
}
