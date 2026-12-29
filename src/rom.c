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

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif
#include "pacifi3d.h"
#include "zip.h"

static char gamename[64];
static const char *parent = "puckman";

/* --- ROM source indexing (directories and ZIP archives) --- */

typedef struct {
    char *path;
    char *basename;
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

static char *rom_strdup(const char *s)
{
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (copy) {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

static const char *path_basename(const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *sep = slash;
    if (bslash && (!sep || bslash > sep)) {
        sep = bslash;
    }
    return sep ? (sep + 1) : path;
}

static int str_eq_nocase(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int has_zip_ext(const char *name)
{
    size_t len = strlen(name);
    if (len < 4) {
        return 0;
    }
    return str_eq_nocase(name + len - 4, ".zip");
}

static void add_zip_source(const char *path)
{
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
    rom_sources[rom_source_count].dir_path = rom_strdup(path);
    rom_sources[rom_source_count].files = NULL;
    rom_sources[rom_source_count].file_count = 0;
    rom_source_count++;
}

static int append_dir_entry(dir_entry **files, size_t *count, size_t *cap,
                            const char *fullpath, const char *basename,
                            size_t size)
{
    if (*count == *cap) {
        size_t new_cap = (*cap == 0) ? 16 : (*cap) * 2;
        dir_entry *tmp = (dir_entry *)realloc(*files, new_cap * sizeof(dir_entry));
        if (!tmp) {
            return -1;
        }
        *files = tmp;
        *cap = new_cap;
    }

    (*files)[*count].path = rom_strdup(fullpath);
    (*files)[*count].basename = rom_strdup(basename);
    if (!(*files)[*count].path || !(*files)[*count].basename) {
        free((*files)[*count].path);
        free((*files)[*count].basename);
        return -1;
    }
    (*files)[*count].size = size;
    (*files)[*count].crc32 = 0;
    (*files)[*count].crc_computed = 0;
    (*count)++;
    return 0;
}

static void add_dir_source(const char *dir_path, int skip_zips)
{
    dir_entry *files = NULL;
    size_t count = 0;
    size_t cap = 0;

    if (rom_source_count >= MAX_ROM_SOURCES) {
        return;
    }

#ifdef _WIN32
    {
        char pattern[512];
        WIN32_FIND_DATAA fd;
        HANDLE hfind;
        int n = snprintf(pattern, sizeof(pattern), "%s/*", dir_path);
        if (n < 0 || (size_t)n >= sizeof(pattern)) {
            return;
        }
        hfind = FindFirstFileA(pattern, &fd);
        if (hfind == INVALID_HANDLE_VALUE) {
            return;
        }
        do {
            char fullpath[512];
            if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) {
                continue;
            }
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                continue;
            }
            if (fd.nFileSizeHigh != 0) {
                continue;
            }
            if (skip_zips && has_zip_ext(fd.cFileName)) {
                continue;
            }
            n = snprintf(fullpath, sizeof(fullpath), "%s/%s", dir_path, fd.cFileName);
            if (n < 0 || (size_t)n >= sizeof(fullpath)) {
                continue;
            }
            if (append_dir_entry(&files, &count, &cap, fullpath,
                                 fd.cFileName, (size_t)fd.nFileSizeLow) != 0) {
                break;
            }
        } while (FindNextFileA(hfind, &fd));
        FindClose(hfind);
    }
#else
    {
        DIR *dp = opendir(dir_path);
        struct dirent *de;
        if (!dp) {
            return;
        }
        while ((de = readdir(dp)) != NULL) {
            char fullpath[512];
            struct stat st;
            int n;

            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
                continue;
            }
            if (skip_zips && has_zip_ext(de->d_name)) {
                continue;
            }

            n = snprintf(fullpath, sizeof(fullpath), "%s/%s", dir_path, de->d_name);
            if (n < 0 || (size_t)n >= sizeof(fullpath)) {
                continue;
            }
            if (stat(fullpath, &st) != 0 || !S_ISREG(st.st_mode)) {
                continue;
            }

            if (append_dir_entry(&files, &count, &cap, fullpath,
                                 de->d_name, (size_t)st.st_size) != 0) {
                break;
            }
        }
        closedir(dp);
    }
#endif

    if (count == 0) {
        free(files);
        return;
    }

    rom_sources[rom_source_count].is_zip = 0;
    rom_sources[rom_source_count].zip = NULL;
    rom_sources[rom_source_count].dir_path = rom_strdup(dir_path);
    rom_sources[rom_source_count].files = files;
    rom_sources[rom_source_count].file_count = count;
    rom_source_count++;
}

static void add_rom_dir(const char *dir)
{
    char path[512];

    snprintf(path, sizeof(path), "%s/%s.zip", dir, gamename);
    add_zip_source(path);
    snprintf(path, sizeof(path), "%s/%s", dir, gamename);
    add_dir_source(path, 0);

    if (strcmp(gamename, parent) != 0) {
        snprintf(path, sizeof(path), "%s/%s.zip", dir, parent);
        add_zip_source(path);
        snprintf(path, sizeof(path), "%s/%s", dir, parent);
        add_dir_source(path, 0);
    }

    add_dir_source(dir, 1);
}

/* The folder that players are told to put ROMs in. */
static const char *rom_home(void)
{
    static char path[512];

    if (path[0] == '\0') {
#ifdef __APPLE__
        /* macOS may run a downloaded app from a temporary place, so "next to
         * the app" can't be relied on. */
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

static void init_rom_sources(void)
{
    add_rom_dir("roms");
    /* when not started from the game's own folder */
    add_rom_dir(rom_home());
}

/* Show an error in a window too, as there may be no terminal to see it in. */
static void rom_error(const char *message)
{
    fprintf(stderr, "Error: %s\n", message);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pacifi3D", message, NULL);
    exit(1);
}

static void free_rom_sources(void)
{
    size_t i, j;
    for (i = 0; i < rom_source_count; i++) {
        rom_source *src = &rom_sources[i];
        if (src->is_zip) {
            zip_close(src->zip);
        } else {
            for (j = 0; j < src->file_count; j++) {
                free(src->files[j].path);
                free(src->files[j].basename);
            }
            free(src->files);
        }
        free(src->dir_path);
    }
    rom_source_count = 0;
}

static int read_dir_entry(dir_entry *de, Uint8 *dst, size_t size)
{
    FILE *fp;
    size_t got;

    if (de->size != size) {
        return -1;
    }
    fp = fopen(de->path, "rb");
    if (!fp) {
        return -1;
    }
    got = fread(dst, 1, size, fp);
    fclose(fp);
    if (got != size) {
        return -1;
    }
    de->crc32 = crc32_calc(dst, size);
    de->crc_computed = 1;
    return 0;
}

static int compute_dir_entry_crc(dir_entry *de)
{
    Uint8 *buf;
    FILE *fp;
    size_t got;

    if (de->crc_computed) {
        return 0;
    }
    buf = (Uint8 *)malloc(de->size > 0 ? de->size : 1);
    if (!buf) {
        return -1;
    }
    fp = fopen(de->path, "rb");
    if (!fp) {
        free(buf);
        return -1;
    }
    got = (de->size > 0) ? fread(buf, 1, de->size, fp) : 0;
    fclose(fp);
    if (got != de->size) {
        free(buf);
        return -1;
    }
    de->crc32 = crc32_calc(buf, de->size);
    de->crc_computed = 1;
    free(buf);
    return 0;
}

static int try_load_zip_entry(const rom_source *src, const zip_entry *e,
                              const char *requested_name, size_t size,
                              Uint8 *dst, Uint32 expected_crc,
                              int warn_on_mismatch)
{
    Uint32 actual_crc;

    if (e->uncomp_size != size) {
        if (warn_on_mismatch) {
            fprintf(stderr,
                    "Warning: %s in %s has size %u (expected %lu)\n",
                    e->name, src->dir_path, e->uncomp_size, (unsigned long)size);
        }
        return 0;
    }

    if (zip_read_entry(src->zip, e, dst, size) != 0) {
        fprintf(stderr, "Warning: failed to read %s from %s\n",
                e->name, src->dir_path);
        return 0;
    }

    actual_crc = crc32_calc(dst, size);
    if (actual_crc != expected_crc) {
        if (warn_on_mismatch) {
            fprintf(stderr,
                    "Warning: %s in %s has CRC %08x (expected %08x)\n",
                    e->name, src->dir_path, actual_crc, expected_crc);
        }
        return 0;
    }

    if (str_eq_nocase(path_basename(e->name), requested_name)) {
        printf("loading %s (from %s, CRC %08x)...\n",
               requested_name, src->dir_path, actual_crc);
    } else {
        printf("loading %s (matched %s in %s, CRC %08x)...\n",
               requested_name, e->name, src->dir_path, actual_crc);
    }
    return 1;
}

static int try_load_dir_entry(const rom_source *src, dir_entry *de,
                              const char *requested_name, size_t size,
                              Uint8 *dst, Uint32 expected_crc,
                              int warn_on_mismatch)
{
    if (de->size != size) {
        if (warn_on_mismatch) {
            fprintf(stderr,
                    "Warning: %s has size %lu (expected %lu)\n",
                    de->path, (unsigned long)de->size, (unsigned long)size);
        }
        return 0;
    }

    if (read_dir_entry(de, dst, size) != 0) {
        fprintf(stderr, "Warning: failed to read %s\n", de->path);
        return 0;
    }

    if (de->crc32 != expected_crc) {
        if (warn_on_mismatch) {
            fprintf(stderr,
                    "Warning: %s has CRC %08x (expected %08x)\n",
                    de->path, de->crc32, expected_crc);
        }
        return 0;
    }

    if (str_eq_nocase(de->basename, requested_name)) {
        printf("loading %s (from %s, CRC %08x)...\n",
               requested_name, src->dir_path, de->crc32);
    } else {
        printf("loading %s (matched %s, CRC %08x)...\n",
               requested_name, de->path, de->crc32);
    }
    return 1;
}

static void rom_load(const char *name, int offset, int size, Uint8 *region, Uint32 crc32)
{
    char message[1024];
    size_t i, j;
    size_t sz = (size_t)size;
    Uint8 *dst = &region[offset];

    /* Pass 1: exact filename match (case-insensitive) + CRC-32 verification */
    for (i = 0; i < rom_source_count; i++) {
        rom_source *src = &rom_sources[i];
        if (src->is_zip) {
            for (j = 0; j < src->zip->count; j++) {
                const zip_entry *e = &src->zip->entries[j];
                if (str_eq_nocase(path_basename(e->name), name)) {
                    if (try_load_zip_entry(src, e, name, sz, dst, crc32, 1)) {
                        return;
                    }
                }
            }
        } else {
            for (j = 0; j < src->file_count; j++) {
                dir_entry *de = &src->files[j];
                if (str_eq_nocase(de->basename, name)) {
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

    snprintf(message, sizeof(message),
             "Could not find the arcade ROM %s (%d bytes, CRC %08x), "
             "which is needed to play \"%s\".\n\n"
             "ROMs are not included with Pacifi3D. "
             "Put your own copy of %s.zip in this folder:\n%s",
             name, size, crc32, gamename, gamename, rom_home());
    free_rom_sources();
    rom_error(message);
}



void load_game(const char *name) {
    char message[1024];

    snprintf(gamename, sizeof(gamename), "%s", name);

    printf("Loading %s\n", name);
    init_rom_sources();

    if (!strcmp(name,"puckman")) {
      printf("Loading Puck Man (Japan, set 1)\n");
      rom_load("pm1_prg1.6e", 0x0000, 0x0800, memory,    0xf36e88ab);
      rom_load("pm1_prg2.6k", 0x0800, 0x0800, memory,    0x618bd9b3);
      rom_load("pm1_prg3.6f", 0x1000, 0x0800, memory,    0x7d177853);
      rom_load("pm1_prg4.6m", 0x1800, 0x0800, memory,    0xd3e8914c);
      rom_load("pm1_prg5.6h", 0x2000, 0x0800, memory,    0x6bf4f625);
      rom_load("pm1_prg6.6n", 0x2800, 0x0800, memory,    0xa948ce83);
      rom_load("pm1_prg7.6j", 0x3000, 0x0800, memory,    0xb6289b26);
      rom_load("pm1_prg8.6p", 0x3800, 0x0800, memory,    0x17a88c13);

      rom_load("pm1_chg1.5e", 0x0000, 0x0800, tilerom,   0x2066a0b7);
      rom_load("pm1_chg2.5h", 0x0800, 0x0800, tilerom,   0x3591b89d);
      rom_load("pm1_chg3.5f", 0x0000, 0x0800, spriterom, 0x9e39323a);
      rom_load("pm1_chg4.5j", 0x0800, 0x0800, spriterom, 0x1b1d9096);
  
      rom_load("pm1-1.7f",    0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("pm1-4.4a",    0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("pm1-3.1m",    0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("pm1-2.3m",    0x0100, 0x0100, soundprom, 0x77245b66);
      
      free_rom_sources();
      return;
    }

    if(!strcmp(name,"puckmanf")) {
      printf("Loading Puckman (Japan set 1 with speedup hack)\n");
      rom_load("namcopac.6e", 0x0000, 0x1000, memory,    0xfee263b3);
      rom_load("nampfast.6f", 0x1000, 0x1000, memory,    0x51b38db9);
      rom_load("namcopac.6h", 0x2000, 0x1000, memory,    0x02083b03);
      rom_load("namcopac.6j", 0x3000, 0x1000, memory,    0x7a36fe55);

      rom_load("pacman.5e",   0x0000, 0x1000, tilerom,   0x0c944964);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);
  
      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }

    if(!strcmp(name,"puckmod")) {
      printf("Loading PuckMan (harder?)\n");
      rom_load("namcopac.6e", 0x0000, 0x1000, memory,    0xfee263b3);
      rom_load("namcopac.6f", 0x1000, 0x1000, memory,    0x39d1fc83);
      rom_load("namcopac.6h", 0x2000, 0x1000, memory,    0x02083b03);
      rom_load("npacmod.6j",  0x3000, 0x1000, memory,    0x7d98d5f5);

      rom_load("pacman.5e",   0x0000, 0x1000, tilerom,   0x0c944964);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);

      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }
    
    if(!strcmp(name,"puckmana")) {
      printf("Loading Puck Man (Alca bootleg)\n");
      rom_load("1.6e",        0x0000, 0x0800, memory,    0x2c0fa0ab);
      rom_load("5.6k",        0x0800, 0x0800, memory,    0xafeca2f1);
      rom_load("2.6f",        0x1000, 0x0800, memory,    0x7d177853);
      rom_load("6.6m",        0x1800, 0x0800, memory,    0xd3e8914c);
      rom_load("3.6h",        0x2000, 0x0800, memory,    0x9045a44c);
      rom_load("7.6n",        0x2800, 0x0800, memory,    0x93f344c5);
      rom_load("4.6j",        0x3000, 0x0800, memory,    0xbed4a077);
      rom_load("8.6p",        0x3800, 0x0800, memory,    0x800be41e);

      rom_load("9a.5e",       0x0000, 0x0800, tilerom,   0x35de2118);
      rom_load("11.5h",       0x0800, 0x0800, tilerom,   0x3591b89d);
      rom_load("10.5f",       0x0000, 0x0800, spriterom, 0x9e39323a);
      rom_load("12.5j",       0x0800, 0x0800, spriterom, 0x1b1d9096);

      rom_load("mb7051.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("6301.4a",     0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("6301.1m",     0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("6301.3m",     0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }

    if(!strcmp(name,"pacman")) {
      printf("Loading Pac-Man (Midway)\n");
      rom_load("pacman.6e",   0x0000, 0x1000, memory,    0xc1e6ab10);
      rom_load("pacman.6f",   0x1000, 0x1000, memory,    0x1a6fb2d4);
      rom_load("pacman.6h",   0x2000, 0x1000, memory,    0xbcdd1beb);
      rom_load("pacman.6j",   0x3000, 0x1000, memory,    0x817d94e3);

      rom_load("pacman.5e",   0x0000, 0x1000, tilerom,   0x0c944964);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);
  
      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }
    
    if(!strcmp(name,"pacmanf")) {
      printf("Loading Pac-Man (Midway, with speedup hack)\n");
      rom_load("pacman.6e",   0x0000, 0x1000, memory,    0xc1e6ab10);
      rom_load("pacfast.6f",  0x1000, 0x1000, memory,    0x720dc3ee);
      rom_load("pacman.6h",   0x2000, 0x1000, memory,    0xbcdd1beb);
      rom_load("pacman.6j",   0x3000, 0x1000, memory,    0x817d94e3);

      rom_load("pacman.5e",   0x0000, 0x1000, tilerom,   0x0c944964);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);
  
      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);

      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }
    
    if(!strcmp(name,"pacmod")) {
      printf("Loading Pac-Man (Midway, harder)\n");
      rom_load("pacmanh.6e",  0x0000, 0x1000, memory,    0x3b2ec270);
      rom_load("pacman.6f",   0x1000, 0x1000, memory,    0x1a6fb2d4);
      rom_load("pacmanh.6h",  0x2000, 0x1000, memory,    0x18811780);
      rom_load("pacmanh.6j",  0x3000, 0x1000, memory,    0x5c96a733);

      rom_load("pacmanh.5e",  0x0000, 0x1000, tilerom,   0x299fb17a);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);
  
      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }

    if(!strcmp(name,"hangly")) {
      printf("Loading Hangly-Man (set 1)\n");
      rom_load("hangly.6e",   0x0000, 0x1000, memory,    0x5fe8610a);
      rom_load("hangly.6f",   0x1000, 0x1000, memory,    0x73726586);
      rom_load("hangly.6h",   0x2000, 0x1000, memory,    0x4e7ef99f);
      rom_load("hangly.6j",   0x3000, 0x1000, memory,    0x7f4147e6);

      rom_load("pacman.5e",   0x0000, 0x1000, tilerom,   0x0c944964);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);

      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }

    if(!strcmp(name,"hangly2")) {
      printf("Loading Hangly-Man (set 2)\n");
      rom_load("hangly.6e",   0x0000, 0x1000, memory,    0x5fe8610a);
      rom_load("hangly2.6f",  0x1000, 0x0800, memory,    0x5ba228bb);
      rom_load("hangly2.6m",  0x1800, 0x0800, memory,    0xbaf5461e);
      rom_load("hangly.6h",   0x2000, 0x1000, memory,    0x4e7ef99f);
      rom_load("hangly2.6j",  0x3000, 0x0800, memory,    0x51305374);
      rom_load("hangly2.6p",  0x3800, 0x0800, memory,    0x427c9d4d);

      rom_load("pacmanh.5e",  0x0000, 0x1000, tilerom,   0x299fb17a);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);

      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }
    
    if(!strcmp(name,"hangly3")) {
      printf("Loading Hangly-Man (set 3)\n");
      rom_load("hm1.6e",      0x0000, 0x0800, memory,    0x9d027c4a);
      rom_load("hm5.6k",      0x0800, 0x0800, memory,    0x194c7189);
      rom_load("hangly2.6f",  0x1000, 0x0800, memory,    0x5ba228bb);
      rom_load("hangly2.6m",  0x1800, 0x0800, memory,    0xbaf5461e);
      rom_load("hm3.6h",      0x2000, 0x0800, memory,    0x08419c4a);
      rom_load("hm7.6n",      0x2800, 0x0800, memory,    0xab74b51f);
      rom_load("hm4.6j",      0x3000, 0x0800, memory,    0x5039b082);
      rom_load("hm8.6p",      0x3800, 0x0800, memory,    0x931770d7);

      rom_load("hm9.5e",      0x0000, 0x0800, tilerom,   0x5f4be3cc);
      rom_load("hm11.5h",     0x0800, 0x0800, tilerom,   0x3591b89d);
      rom_load("hm10.5f",     0x0000, 0x0800, spriterom, 0x9e39323a);
      rom_load("hm12.5j",     0x0800, 0x0800, spriterom, 0x1b1d9096);

      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);

      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }

    if(!strcmp(name,"newpuckx")) {
      printf("Loading New Puck-X\n");
      rom_load("puckman.6e",  0x0000, 0x1000, memory,    0xa8ae23c5);
      rom_load("pacman.6f",   0x1000, 0x1000, memory,    0x1a6fb2d4);
      rom_load("puckman.6h",  0x2000, 0x1000, memory,    0x197443f8);
      rom_load("puckman.6j",  0x3000, 0x1000, memory,    0x2e64a3ba);

      rom_load("pacman.5e",   0x0000, 0x1000, tilerom,   0x0c944964);
      rom_load("pacman.5f",   0x0000, 0x1000, spriterom, 0x958fedf9);

      rom_load("82s123.7f",   0x0000, 0x0020, prom,      0x2fc650bd);
      rom_load("82s126.4a",   0x0020, 0x0100, prom,      0x3eb3a8e4);
  
      rom_load("82s126.1m",   0x0000, 0x0100, soundprom, 0xa9cc86bf);
      rom_load("82s126.3m",   0x0100, 0x0100, soundprom, 0x77245b66);
      free_rom_sources();
      return;
    }


    free_rom_sources();
    snprintf(message, sizeof(message),
             "Unknown romset: %s\n\nSupported sets are:\n"
             GAMES_1 " "
             GAMES_2, name);
    rom_error(message);
}
