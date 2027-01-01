/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * should be able to load and play most versions of pacman.
 * however pacifi3d only works well if the game sticks to the original
 * tiles / sprites.
 * so we have:
 *    puckman
 *    puckmana
 *    puckmanf
 *    pacman
 *    pacmanf
 *    puckmod
 *    pacmod
 *    hangly
 *    hangly2
 *    hangly3
 *    newpuckx
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pacifi3d.h"
#include "zip.h"

static char gamename[64];
static const char *parent = "puckman";

/* every game that load_set knows, with the usual ones first */
static const char *const games[] = {
    "puckman", "pacman", "puckmana", "puckmanf", "pacmanf",  "puckmod",
    "pacmod",  "hangly", "hangly2",  "hangly3",  "newpuckx",
};

/* the first ROM that a game needs and which wasn't found */
static struct {
    const char *name; /* NULL if there are none */
    int size;
    Uint32 crc32;
} missing;

/* --- ROM source indexing (directories and ZIP archives) --- */

typedef struct {
    char *path;
    size_t size;
    Uint32 crc32;
    int crc_computed;
} dir_entry;

typedef struct {
    int is_zip;
    zip_archive *zip;
    char *dir_path;
    dir_entry *files;
    size_t file_count;
} rom_source;

#define MAX_ROM_SOURCES 16
static rom_source rom_sources[MAX_ROM_SOURCES];
static size_t rom_source_count = 0;

static const char *path_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *sep = slash;
    if (bslash && (!sep || bslash > sep)) {
        sep = bslash;
    }
    return sep ? (sep + 1) : path;
}

static int has_zip_ext(const char *name) {
    size_t len = strlen(name);
    if (len < 4) {
        return 0;
    }
    return SDL_strcasecmp(name + len - 4, ".zip") == 0;
}

static void add_zip_source(const char *path) {
    zip_archive *za;
    if (rom_source_count >= MAX_ROM_SOURCES) {
        return;
    }
    za = zip_open(path);
    if (!za) {
        return;
    }
    rom_sources[rom_source_count].is_zip = 1;
    rom_sources[rom_source_count].zip = za;
    rom_sources[rom_source_count].dir_path = SDL_strdup(path);
    rom_sources[rom_source_count].files = NULL;
    rom_sources[rom_source_count].file_count = 0;
    rom_source_count++;
}

typedef struct {
    dir_entry *files;
    size_t count, space;
    bool skip_zips;
} dir_listing;

/* called by SDL for each thing in a folder */
static SDL_EnumerationResult SDLCALL add_dir_entry(void *userdata, const char *dir,
                                                   const char *name) {
    dir_listing *list = userdata;
    dir_entry entry = {0};
    SDL_PathInfo info;

    if (list->skip_zips && has_zip_ext(name)) return SDL_ENUM_CONTINUE;
    if (SDL_asprintf(&entry.path, "%s%s", dir, name) < 0) return SDL_ENUM_FAILURE;
    if (!SDL_GetPathInfo(entry.path, &info) || info.type != SDL_PATHTYPE_FILE) {
        SDL_free(entry.path);
        return SDL_ENUM_CONTINUE;
    }

    if (list->count == list->space) {
        size_t space = list->space ? list->space * 2 : 16;
        dir_entry *files = SDL_realloc(list->files, space * sizeof(dir_entry));
        if (files == NULL) {
            SDL_free(entry.path);
            return SDL_ENUM_FAILURE;
        }
        list->files = files;
        list->space = space;
    }
    entry.size = (size_t)info.size;
    list->files[list->count++] = entry;
    return SDL_ENUM_CONTINUE;
}

static void add_dir_source(const char *dir_path, bool skip_zips) {
    dir_listing list = {0};
    rom_source *src;

    if (rom_source_count >= MAX_ROM_SOURCES) return;

    list.skip_zips = skip_zips;
    SDL_EnumerateDirectory(dir_path, add_dir_entry, &list);
    if (list.count == 0) return;

    src = &rom_sources[rom_source_count++];
    src->is_zip = 0;
    src->zip = NULL;
    src->dir_path = SDL_strdup(dir_path);
    src->files = list.files;
    src->file_count = list.count;
}

static void add_rom_dir(const char *dir) {
    char path[512];

    snprintf(path, sizeof(path), "%s/%s.zip", dir, gamename);
    add_zip_source(path);
    snprintf(path, sizeof(path), "%s/%s", dir, gamename);
    add_dir_source(path, false);

    if (strcmp(gamename, parent) != 0) {
        snprintf(path, sizeof(path), "%s/%s.zip", dir, parent);
        add_zip_source(path);
        snprintf(path, sizeof(path), "%s/%s", dir, parent);
        add_dir_source(path, false);
    }

    add_dir_source(dir, true);
}

/* The folder that players are told to put ROMs in. */
const char *rom_home(void) {
    static char path[512];

    if (path[0] == '\0') {
#if defined(__APPLE__) || defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_EMSCRIPTEN)
        /* macOS may run a downloaded app from a temporary place, so "next to
         * the app" can't be relied on. Android has no such place at all, and
         * browsers only keep this one. */
        char *pref = SDL_GetPrefPath(NULL, "Pacifi3D");
        snprintf(path, sizeof(path), "%sroms", pref ? pref : "");
        SDL_free(pref);
        SDL_CreateDirectory(path);
#else
        const char *base = SDL_GetBasePath();
        snprintf(path, sizeof(path), "%sroms", base ? base : "");
#endif
    }
    return path;
}

static void init_rom_sources(void) {
    add_rom_dir("roms");
    /* when not started from the game's own folder */
    add_rom_dir(rom_home());
}

static void free_rom_sources(void) {
    size_t i, j;
    for (i = 0; i < rom_source_count; i++) {
        rom_source *src = &rom_sources[i];
        if (src->is_zip) {
            zip_close(src->zip);
        } else {
            for (j = 0; j < src->file_count; j++) {
                SDL_free(src->files[j].path);
            }
            SDL_free(src->files);
        }
        SDL_free(src->dir_path);
    }
    rom_source_count = 0;
}

/* NULL if it can't be read. To be freed with SDL_free. */
static Uint8 *read_dir_entry(dir_entry *de) {
    size_t got;
    Uint8 *data = SDL_LoadFile(de->path, &got);

    if (data != NULL && got != de->size) {
        SDL_free(data);
        return NULL;
    }
    if (data != NULL) {
        de->crc32 = SDL_crc32(0, data, got);
        de->crc_computed = 1;
    }
    return data;
}

static int compute_dir_entry_crc(dir_entry *de) {
    if (!de->crc_computed) SDL_free(read_dir_entry(de));
    return de->crc_computed ? 0 : -1;
}

static int try_load_zip_entry(const rom_source *src, const zip_entry *e, const char *requested_name,
                              size_t size, Uint8 *dst, Uint32 expected_crc, int warn_on_mismatch) {
    Uint32 actual_crc;

    if (e->uncomp_size != size) {
        if (warn_on_mismatch) {
            fprintf(stderr, "Warning: %s in %s has size %u (expected %lu)\n", e->name,
                    src->dir_path, e->uncomp_size, (unsigned long)size);
        }
        return 0;
    }

    if (zip_read_entry(src->zip, e, dst, size) != 0) {
        fprintf(stderr, "Warning: failed to read %s from %s\n", e->name, src->dir_path);
        return 0;
    }

    actual_crc = SDL_crc32(0, dst, size);
    if (actual_crc != expected_crc) {
        if (warn_on_mismatch) {
            fprintf(stderr, "Warning: %s in %s has CRC %08x (expected %08x)\n", e->name,
                    src->dir_path, actual_crc, expected_crc);
        }
        return 0;
    }

    if (SDL_strcasecmp(path_basename(e->name), requested_name) == 0) {
        printf("loading %s (from %s, CRC %08x)...\n", requested_name, src->dir_path, actual_crc);
    } else {
        printf("loading %s (matched %s in %s, CRC %08x)...\n", requested_name, e->name,
               src->dir_path, actual_crc);
    }
    return 1;
}

static int try_load_dir_entry(const rom_source *src, dir_entry *de, const char *requested_name,
                              size_t size, Uint8 *dst, Uint32 expected_crc, int warn_on_mismatch) {
    Uint8 *data;

    if (de->size != size) {
        if (warn_on_mismatch) {
            fprintf(stderr, "Warning: %s has size %lu (expected %lu)\n", de->path,
                    (unsigned long)de->size, (unsigned long)size);
        }
        return 0;
    }

    data = read_dir_entry(de);
    if (data == NULL) {
        fprintf(stderr, "Warning: failed to read %s\n", de->path);
        return 0;
    }
    memcpy(dst, data, size);
    SDL_free(data);

    if (de->crc32 != expected_crc) {
        if (warn_on_mismatch) {
            fprintf(stderr, "Warning: %s has CRC %08x (expected %08x)\n", de->path, de->crc32,
                    expected_crc);
        }
        return 0;
    }

    if (SDL_strcasecmp(path_basename(de->path), requested_name) == 0) {
        printf("loading %s (from %s, CRC %08x)...\n", requested_name, src->dir_path, de->crc32);
    } else {
        printf("loading %s (matched %s, CRC %08x)...\n", requested_name, de->path, de->crc32);
    }
    return 1;
}

static void rom_load(const char *name, int offset, int size, Uint8 *region, Uint32 crc32) {
    size_t i, j;
    size_t sz = (size_t)size;
    Uint8 *dst = &region[offset];

    /* the game can't be played, so don't look for the rest */
    if (missing.name != NULL) return;

    /* Pass 1: exact filename match (case-insensitive) + CRC-32 verification */
    for (i = 0; i < rom_source_count; i++) {
        rom_source *src = &rom_sources[i];
        if (src->is_zip) {
            for (j = 0; j < src->zip->count; j++) {
                const zip_entry *e = &src->zip->entries[j];
                if (SDL_strcasecmp(path_basename(e->name), name) == 0) {
                    if (try_load_zip_entry(src, e, name, sz, dst, crc32, 1)) {
                        return;
                    }
                }
            }
        } else {
            for (j = 0; j < src->file_count; j++) {
                dir_entry *de = &src->files[j];
                if (SDL_strcasecmp(path_basename(de->path), name) == 0) {
                    if (try_load_dir_entry(src, de, name, sz, dst, crc32, 1)) {
                        return;
                    }
                }
            }
        }
    }

    /* Pass 2: fallback match by size + CRC-32 regardless of filename */
    for (i = 0; i < rom_source_count; i++) {
        rom_source *src = &rom_sources[i];
        if (src->is_zip) {
            for (j = 0; j < src->zip->count; j++) {
                const zip_entry *e = &src->zip->entries[j];
                if (e->uncomp_size == sz && e->crc32 == crc32) {
                    if (try_load_zip_entry(src, e, name, sz, dst, crc32, 0)) {
                        return;
                    }
                }
            }
        } else {
            for (j = 0; j < src->file_count; j++) {
                dir_entry *de = &src->files[j];
                if (de->size == sz && compute_dir_entry_crc(de) == 0 && de->crc32 == crc32) {
                    if (try_load_dir_entry(src, de, name, sz, dst, crc32, 0)) {
                        return;
                    }
                }
            }
        }
    }

    missing.name = name;
    missing.size = size;
    missing.crc32 = crc32;
}

/* false if it is unknown, or something is missing */
static bool load_set(const char *name) {
    missing.name = NULL;

    if (!strcmp(name, "puckman")) {
        printf("Loading Puck Man (Japan, set 1)\n");
        rom_load("pm1_prg1.6e", 0x0000, 0x0800, memory, 0xf36e88ab);
        rom_load("pm1_prg2.6k", 0x0800, 0x0800, memory, 0x618bd9b3);
        rom_load("pm1_prg3.6f", 0x1000, 0x0800, memory, 0x7d177853);
        rom_load("pm1_prg4.6m", 0x1800, 0x0800, memory, 0xd3e8914c);
        rom_load("pm1_prg5.6h", 0x2000, 0x0800, memory, 0x6bf4f625);
        rom_load("pm1_prg6.6n", 0x2800, 0x0800, memory, 0xa948ce83);
        rom_load("pm1_prg7.6j", 0x3000, 0x0800, memory, 0xb6289b26);
        rom_load("pm1_prg8.6p", 0x3800, 0x0800, memory, 0x17a88c13);

        rom_load("pm1_chg1.5e", 0x0000, 0x0800, tilerom, 0x2066a0b7);
        rom_load("pm1_chg2.5h", 0x0800, 0x0800, tilerom, 0x3591b89d);
        rom_load("pm1_chg3.5f", 0x0000, 0x0800, spriterom, 0x9e39323a);
        rom_load("pm1_chg4.5j", 0x0800, 0x0800, spriterom, 0x1b1d9096);

        rom_load("pm1-1.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("pm1-4.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("pm1-3.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("pm1-2.3m", 0x0100, 0x0100, soundprom, 0x77245b66);

        return missing.name == NULL;
    }

    if (!strcmp(name, "puckmanf")) {
        printf("Loading Puckman (Japan set 1 with speedup hack)\n");
        rom_load("namcopac.6e", 0x0000, 0x1000, memory, 0xfee263b3);
        rom_load("nampfast.6f", 0x1000, 0x1000, memory, 0x51b38db9);
        rom_load("namcopac.6h", 0x2000, 0x1000, memory, 0x02083b03);
        rom_load("namcopac.6j", 0x3000, 0x1000, memory, 0x7a36fe55);

        rom_load("pacman.5e", 0x0000, 0x1000, tilerom, 0x0c944964);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "puckmod")) {
        printf("Loading PuckMan (harder?)\n");
        rom_load("namcopac.6e", 0x0000, 0x1000, memory, 0xfee263b3);
        rom_load("namcopac.6f", 0x1000, 0x1000, memory, 0x39d1fc83);
        rom_load("namcopac.6h", 0x2000, 0x1000, memory, 0x02083b03);
        rom_load("npacmod.6j", 0x3000, 0x1000, memory, 0x7d98d5f5);

        rom_load("pacman.5e", 0x0000, 0x1000, tilerom, 0x0c944964);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "puckmana")) {
        printf("Loading Puck Man (Alca bootleg)\n");
        rom_load("1.6e", 0x0000, 0x0800, memory, 0x2c0fa0ab);
        rom_load("5.6k", 0x0800, 0x0800, memory, 0xafeca2f1);
        rom_load("2.6f", 0x1000, 0x0800, memory, 0x7d177853);
        rom_load("6.6m", 0x1800, 0x0800, memory, 0xd3e8914c);
        rom_load("3.6h", 0x2000, 0x0800, memory, 0x9045a44c);
        rom_load("7.6n", 0x2800, 0x0800, memory, 0x93f344c5);
        rom_load("4.6j", 0x3000, 0x0800, memory, 0xbed4a077);
        rom_load("8.6p", 0x3800, 0x0800, memory, 0x800be41e);

        rom_load("9a.5e", 0x0000, 0x0800, tilerom, 0x35de2118);
        rom_load("11.5h", 0x0800, 0x0800, tilerom, 0x3591b89d);
        rom_load("10.5f", 0x0000, 0x0800, spriterom, 0x9e39323a);
        rom_load("12.5j", 0x0800, 0x0800, spriterom, 0x1b1d9096);

        rom_load("mb7051.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("6301.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("6301.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("6301.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "pacman")) {
        printf("Loading Pac-Man (Midway)\n");
        rom_load("pacman.6e", 0x0000, 0x1000, memory, 0xc1e6ab10);
        rom_load("pacman.6f", 0x1000, 0x1000, memory, 0x1a6fb2d4);
        rom_load("pacman.6h", 0x2000, 0x1000, memory, 0xbcdd1beb);
        rom_load("pacman.6j", 0x3000, 0x1000, memory, 0x817d94e3);

        rom_load("pacman.5e", 0x0000, 0x1000, tilerom, 0x0c944964);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "pacmanf")) {
        printf("Loading Pac-Man (Midway, with speedup hack)\n");
        rom_load("pacman.6e", 0x0000, 0x1000, memory, 0xc1e6ab10);
        rom_load("pacfast.6f", 0x1000, 0x1000, memory, 0x720dc3ee);
        rom_load("pacman.6h", 0x2000, 0x1000, memory, 0xbcdd1beb);
        rom_load("pacman.6j", 0x3000, 0x1000, memory, 0x817d94e3);

        rom_load("pacman.5e", 0x0000, 0x1000, tilerom, 0x0c944964);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "pacmod")) {
        printf("Loading Pac-Man (Midway, harder)\n");
        rom_load("pacmanh.6e", 0x0000, 0x1000, memory, 0x3b2ec270);
        rom_load("pacman.6f", 0x1000, 0x1000, memory, 0x1a6fb2d4);
        rom_load("pacmanh.6h", 0x2000, 0x1000, memory, 0x18811780);
        rom_load("pacmanh.6j", 0x3000, 0x1000, memory, 0x5c96a733);

        rom_load("pacmanh.5e", 0x0000, 0x1000, tilerom, 0x299fb17a);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "hangly")) {
        printf("Loading Hangly-Man (set 1)\n");
        rom_load("hangly.6e", 0x0000, 0x1000, memory, 0x5fe8610a);
        rom_load("hangly.6f", 0x1000, 0x1000, memory, 0x73726586);
        rom_load("hangly.6h", 0x2000, 0x1000, memory, 0x4e7ef99f);
        rom_load("hangly.6j", 0x3000, 0x1000, memory, 0x7f4147e6);

        rom_load("pacman.5e", 0x0000, 0x1000, tilerom, 0x0c944964);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "hangly2")) {
        printf("Loading Hangly-Man (set 2)\n");
        rom_load("hangly.6e", 0x0000, 0x1000, memory, 0x5fe8610a);
        rom_load("hangly2.6f", 0x1000, 0x0800, memory, 0x5ba228bb);
        rom_load("hangly2.6m", 0x1800, 0x0800, memory, 0xbaf5461e);
        rom_load("hangly.6h", 0x2000, 0x1000, memory, 0x4e7ef99f);
        rom_load("hangly2.6j", 0x3000, 0x0800, memory, 0x51305374);
        rom_load("hangly2.6p", 0x3800, 0x0800, memory, 0x427c9d4d);

        rom_load("pacmanh.5e", 0x0000, 0x1000, tilerom, 0x299fb17a);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "hangly3")) {
        printf("Loading Hangly-Man (set 3)\n");
        rom_load("hm1.6e", 0x0000, 0x0800, memory, 0x9d027c4a);
        rom_load("hm5.6k", 0x0800, 0x0800, memory, 0x194c7189);
        rom_load("hangly2.6f", 0x1000, 0x0800, memory, 0x5ba228bb);
        rom_load("hangly2.6m", 0x1800, 0x0800, memory, 0xbaf5461e);
        rom_load("hm3.6h", 0x2000, 0x0800, memory, 0x08419c4a);
        rom_load("hm7.6n", 0x2800, 0x0800, memory, 0xab74b51f);
        rom_load("hm4.6j", 0x3000, 0x0800, memory, 0x5039b082);
        rom_load("hm8.6p", 0x3800, 0x0800, memory, 0x931770d7);

        rom_load("hm9.5e", 0x0000, 0x0800, tilerom, 0x5f4be3cc);
        rom_load("hm11.5h", 0x0800, 0x0800, tilerom, 0x3591b89d);
        rom_load("hm10.5f", 0x0000, 0x0800, spriterom, 0x9e39323a);
        rom_load("hm12.5j", 0x0800, 0x0800, spriterom, 0x1b1d9096);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    if (!strcmp(name, "newpuckx")) {
        printf("Loading New Puck-X\n");
        rom_load("puckman.6e", 0x0000, 0x1000, memory, 0xa8ae23c5);
        rom_load("pacman.6f", 0x1000, 0x1000, memory, 0x1a6fb2d4);
        rom_load("puckman.6h", 0x2000, 0x1000, memory, 0x197443f8);
        rom_load("puckman.6j", 0x3000, 0x1000, memory, 0x2e64a3ba);

        rom_load("pacman.5e", 0x0000, 0x1000, tilerom, 0x0c944964);
        rom_load("pacman.5f", 0x0000, 0x1000, spriterom, 0x958fedf9);

        rom_load("82s123.7f", 0x0000, 0x0020, prom, 0x2fc650bd);
        rom_load("82s126.4a", 0x0020, 0x0100, prom, 0x3eb3a8e4);

        rom_load("82s126.1m", 0x0000, 0x0100, soundprom, 0xa9cc86bf);
        rom_load("82s126.3m", 0x0100, 0x0100, soundprom, 0x77245b66);
        return missing.name == NULL;
    }

    return false;
}

void load_game(const char *name) {
    bool found;

    snprintf(gamename, sizeof(gamename), "%s", name);

    printf("Loading %s\n", name);
    init_rom_sources();
    found = load_set(name);
    free_rom_sources();

    if (found) return;
    if (missing.name == NULL) {
        fatal_error("Unknown romset: %s\n\nSupported sets are:\n" GAMES_1 " " GAMES_2, name);
    }
    fatal_error(
        "Could not find the arcade ROM %s (%d bytes, CRC %08x), "
        "which is needed to play \"%s\".\n\n"
        "ROMs are not included with Pacifi3D. "
        "Put your own copy of %s.zip in this folder:\n%s",
        missing.name, missing.size, missing.crc32, name, name, rom_home());
}

bool load_any_game(void) {
    char **zips = SDL_GlobDirectory(rom_home(), "*.zip", SDL_GLOB_CASEINSENSITIVE, NULL);
    char path[1024];
    bool found = false;
    size_t i;

    for (i = 0; zips != NULL && zips[i] != NULL; i++) {
        snprintf(path, sizeof(path), "%s/%s", rom_home(), zips[i]);
        add_zip_source(path);
    }
    SDL_free(zips);

    for (i = 0; i < SDL_arraysize(games) && !found; i++) found = load_set(games[i]);
    free_rom_sources();
    return found;
}
