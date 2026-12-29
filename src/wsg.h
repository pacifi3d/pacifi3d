/*
 * wsg.h
 *
 * Pac-Man's sound chip, Namco's waveform sound generator
 */

#ifndef WSG_H
#define WSG_H

#include <SDL3/SDL.h>

#define WSG_REGISTERS 0x20

/* samples made a second */
#define WSG_RATE 48000

/* waves is 8 waveforms of 32 samples, from the sound PROM */
void wsg_init(const Uint8 *waves);
void wsg_enable(bool on);
void wsg_write(int reg, Uint8 value);
void wsg_generate(Sint16 *samples, int count);

#endif /* WSG_H */
