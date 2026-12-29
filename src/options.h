/*
 * options.h
 *
 * What can be given on the command line
 */

#ifndef OPTIONS_H
#define OPTIONS_H

/* Returns the name of the game to play. Exits if there is nothing to play, such
 * as after showing the help or a mistake. */
const char *options_read(int argc, char *argv[]);

#endif /* OPTIONS_H */
