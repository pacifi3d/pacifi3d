/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * zipcheck.c
 *
 * Decompresses good and damaged data made by run.py, and compares the results
 * with what they should be. Each piece of data ends at a page of memory that
 * can't be used, so going past the end of it stops the program.
 */

#define _GNU_SOURCE
#include <sys/mman.h>
#include <stdio.h>
#include "../src/zip.c"

#define SPACE 65536
#define PAGE  4096

static uint8_t *guarded(void) {
    uint8_t *space = mmap(NULL, SPACE + PAGE, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (space == MAP_FAILED || mprotect(space + SPACE, PAGE, PROT_NONE) != 0) exit(2);
    return space + SPACE;       /* the end */
}


int main(int argc, char *argv[]) {
    uint32_t header[3];         /* size, compressed size, whether it's good */
    uint8_t *in_end = guarded(), *out_end = guarded();
    static uint8_t expected[SPACE];
    FILE *file = argc > 1 ? fopen(argv[1], "rb") : NULL;
    int good = 0, damaged = 0, wrong = 0;

    if (file == NULL) return 2;
    while (fread(header, sizeof(header), 1, file) == 1) {
        uint32_t size = header[0], packed = header[1];
        int result;

        if (size > SPACE || packed > SPACE) return 2;
        if (fread(expected, 1, size, file) != size) return 2;
        if (fread(in_end - packed, 1, packed, file) != packed) return 2;

        result = inflate_raw(in_end - packed, packed, out_end - size, size);
        if (header[2]) {
            good++;
            if (result != 0 || memcmp(out_end - size, expected, size) != 0) wrong++;
        } else {
            damaged++;
            if (result == 0) wrong++;
        }
    }
    fclose(file);
    printf("%d good and %d damaged, %d wrong\n", good, damaged, wrong);
    return wrong != 0 || good == 0 || damaged == 0;
}
