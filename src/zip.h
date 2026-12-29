/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

#ifndef _ZIP_H
#define _ZIP_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    char *name;
    uint32_t crc32;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint32_t local_header_offset;
    uint16_t method;
} zip_entry;

typedef struct {
    char *path;
    zip_entry *entries;
    size_t count;
} zip_archive;

/* Compute standard IEEE 802.3 CRC-32 (matching MAME / ZIP). */
uint32_t crc32_calc(const uint8_t *data, size_t len);

/* Open a ZIP archive and parse its Central Directory. Returns NULL on failure. */
zip_archive *zip_open(const char *path);

/* Close a ZIP archive and free all associated memory. */
void zip_close(zip_archive *za);

/* Read and decompress a single entry into out (must be entry->uncomp_size bytes).
 * Supports STORE (0) and DEFLATE (8). Returns 0 on success, -1 on error. */
int zip_read_entry(const zip_archive *za, const zip_entry *entry,
                   uint8_t *out, size_t out_size);

#endif /* _ZIP_H */
