/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * CRC-32 and a small ZIP reader. Files are decompressed by puff, from zlib.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zip.h"
#include "puff/puff.h"

/* --- Little-endian readers (safe under strict aliasing / alignment) --- */

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

/* --- IEEE 802.3 CRC-32 --- */

static uint32_t crc_table[256];
static int crc_table_ready = 0;

static void crc32_init_table(void)
{
    uint32_t i;
    for (i = 0; i < 256; i++) {
        uint32_t c = i;
        int k;
        for (k = 0; k < 8; k++) {
            c = (c & 1u) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
        }
        crc_table[i] = c;
    }
    crc_table_ready = 1;
}

uint32_t crc32_calc(const uint8_t *data, size_t len)
{
    uint32_t c = 0xffffffffu;
    size_t i;

    if (!crc_table_ready) {
        crc32_init_table();
    }
    for (i = 0; i < len; i++) {
        c = crc_table[(c ^ data[i]) & 0xffu] ^ (c >> 8);
    }
    return c ^ 0xffffffffu;
}

/* the whole of out must be filled */
static int inflate_raw(const uint8_t *in, size_t inlen, uint8_t *out, size_t outlen)
{
    unsigned long source_len = (unsigned long)inlen;
    unsigned long dest_len = (unsigned long)outlen;

    if (puff(out, &dest_len, in, &source_len) != 0) {
        return -1;
    }
    return (dest_len == outlen) ? 0 : -1;
}

/* --- ZIP archive reader --- */

#define ZIP_EOCD_SIG   0x06054b50u
#define ZIP_CDFH_SIG   0x02014b50u
#define ZIP_LFH_SIG    0x04034b50u
#define ZIP_EOCD_SIZE  22
#define ZIP_CDFH_SIZE  46
#define ZIP_LFH_SIZE   30
#define ZIP_MAX_COMMENT 65535

static char *zip_strdup(const char *src)
{
    size_t len = strlen(src);
    char *copy = (char *)malloc(len + 1);
    if (copy) {
        memcpy(copy, src, len + 1);
    }
    return copy;
}

zip_archive *zip_open(const char *path)
{
    FILE *fp;
    long file_size;
    size_t search_len, read_pos, i;
    uint8_t *tail;
    long eocd_rel = -1;
    uint16_t disk_num, cd_disk, disk_entries, total_entries;
    uint32_t cd_size, cd_offset;
    uint8_t *cd_buf;
    size_t pos;
    zip_archive *za;

    fp = fopen(path, "rb");
    if (!fp) {
        return NULL;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    file_size = ftell(fp);
    if (file_size < ZIP_EOCD_SIZE) {
        fclose(fp);
        return NULL;
    }

    search_len = (file_size < ZIP_EOCD_SIZE + ZIP_MAX_COMMENT)
        ? (size_t)file_size
        : (size_t)(ZIP_EOCD_SIZE + ZIP_MAX_COMMENT);
    read_pos = (size_t)file_size - search_len;

    tail = (uint8_t *)malloc(search_len);
    if (!tail) {
        fclose(fp);
        return NULL;
    }

    if (fseek(fp, (long)read_pos, SEEK_SET) != 0 ||
        fread(tail, 1, search_len, fp) != search_len) {
        free(tail);
        fclose(fp);
        return NULL;
    }

    for (i = search_len - ZIP_EOCD_SIZE + 1; i > 0; i--) {
        size_t off = i - 1;
        if (read_le32(tail + off) == ZIP_EOCD_SIG) {
            uint16_t comment_len = read_le16(tail + off + 20);
            if (off + ZIP_EOCD_SIZE + comment_len == search_len) {
                eocd_rel = (long)off;
                break;
            }
        }
    }

    if (eocd_rel < 0) {
        free(tail);
        fclose(fp);
        return NULL;
    }

    disk_num = read_le16(tail + eocd_rel + 4);
    cd_disk = read_le16(tail + eocd_rel + 6);
    disk_entries = read_le16(tail + eocd_rel + 8);
    total_entries = read_le16(tail + eocd_rel + 10);
    cd_size = read_le32(tail + eocd_rel + 12);
    cd_offset = read_le32(tail + eocd_rel + 16);
    free(tail);

    /* Reject multi-disk archives and invalid central directory bounds */
    if (disk_num != 0 || cd_disk != 0 || disk_entries != total_entries ||
        cd_offset > (uint32_t)file_size ||
        cd_size > (uint32_t)file_size - cd_offset) {
        fclose(fp);
        return NULL;
    }

    cd_buf = (cd_size > 0) ? (uint8_t *)malloc(cd_size) : NULL;
    if (cd_size > 0 && !cd_buf) {
        fclose(fp);
        return NULL;
    }

    if (cd_size > 0 &&
        (fseek(fp, (long)cd_offset, SEEK_SET) != 0 ||
         fread(cd_buf, 1, cd_size, fp) != cd_size)) {
        free(cd_buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);

    za = (zip_archive *)calloc(1, sizeof(zip_archive));
    if (!za) {
        free(cd_buf);
        return NULL;
    }
    za->path = zip_strdup(path);
    za->entries = (total_entries > 0)
        ? (zip_entry *)calloc(total_entries, sizeof(zip_entry))
        : NULL;
    if (!za->path || (total_entries > 0 && !za->entries)) {
        free(cd_buf);
        zip_close(za);
        return NULL;
    }

    pos = 0;
    for (i = 0; i < total_entries; i++) {
        uint16_t name_len, extra_len, comment_len;
        char *name;

        if (pos + ZIP_CDFH_SIZE > cd_size ||
            read_le32(cd_buf + pos) != ZIP_CDFH_SIG) {
            break;
        }

        name_len = read_le16(cd_buf + pos + 28);
        extra_len = read_le16(cd_buf + pos + 30);
        comment_len = read_le16(cd_buf + pos + 32);

        if (pos + ZIP_CDFH_SIZE + name_len + extra_len + comment_len > cd_size) {
            break;
        }

        name = (char *)malloc((size_t)name_len + 1);
        if (!name) {
            break;
        }
        memcpy(name, cd_buf + pos + ZIP_CDFH_SIZE, name_len);
        name[name_len] = '\0';

        /* Skip directory entries */
        if (name_len > 0 && name[name_len - 1] != '/' && name[name_len - 1] != '\\') {
            zip_entry *e = &za->entries[za->count++];
            e->name = name;
            e->method = read_le16(cd_buf + pos + 10);
            e->crc32 = read_le32(cd_buf + pos + 16);
            e->comp_size = read_le32(cd_buf + pos + 20);
            e->uncomp_size = read_le32(cd_buf + pos + 24);
            e->local_header_offset = read_le32(cd_buf + pos + 42);
        } else {
            free(name);
        }

        pos += ZIP_CDFH_SIZE + name_len + extra_len + comment_len;
    }

    free(cd_buf);
    return za;
}

void zip_close(zip_archive *za)
{
    size_t i;
    if (!za) {
        return;
    }
    if (za->entries) {
        for (i = 0; i < za->count; i++) {
            free(za->entries[i].name);
        }
        free(za->entries);
    }
    free(za->path);
    free(za);
}

int zip_read_entry(const zip_archive *za, const zip_entry *entry,
                   uint8_t *out, size_t out_size)
{
    FILE *fp;
    uint8_t lfh[ZIP_LFH_SIZE];
    uint16_t name_len, extra_len;
    long data_offset;
    uint8_t *comp_buf;
    int rc = -1;

    if (!za || !entry || !out || entry->uncomp_size != out_size) {
        return -1;
    }

    fp = fopen(za->path, "rb");
    if (!fp) {
        return -1;
    }

    if (fseek(fp, (long)entry->local_header_offset, SEEK_SET) != 0 ||
        fread(lfh, 1, ZIP_LFH_SIZE, fp) != ZIP_LFH_SIZE ||
        read_le32(lfh) != ZIP_LFH_SIG) {
        fclose(fp);
        return -1;
    }

    name_len = read_le16(lfh + 26);
    extra_len = read_le16(lfh + 28);
    data_offset = (long)entry->local_header_offset + ZIP_LFH_SIZE + name_len + extra_len;

    if (fseek(fp, data_offset, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }

    if (entry->method == 0) {
        /* STORE */
        if (entry->comp_size == out_size && fread(out, 1, out_size, fp) == out_size) {
            rc = 0;
        }
        fclose(fp);
        return rc;
    }

    if (entry->method != 8) {
        fclose(fp);
        return -1;
    }

    /* DEFLATE */
    comp_buf = (uint8_t *)malloc(entry->comp_size);
    if (!comp_buf) {
        fclose(fp);
        return -1;
    }

    if (fread(comp_buf, 1, entry->comp_size, fp) == entry->comp_size) {
        rc = inflate_raw(comp_buf, entry->comp_size, out, out_size);
    }

    free(comp_buf);
    fclose(fp);
    return rc;
}
