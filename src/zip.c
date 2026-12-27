/*
 * Minimal self-contained CRC-32, ZIP reader, and RFC 1951 DEFLATE inflater.
 * Zero external dependencies so builds stay portable across Linux, macOS, and MinGW.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zip.h"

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

/* --- RFC 1951 raw DEFLATE inflater --- */

#define INF_MAXBITS 15
#define INF_MAXLCODES 286
#define INF_MAXDCODES 30
#define INF_MAXCODES (INF_MAXLCODES + INF_MAXDCODES)
#define INF_FIXLCODES 288

typedef struct {
    const uint8_t *in;
    size_t inlen;
    size_t inpos;

    uint8_t *out;
    size_t outlen;
    size_t outpos;

    uint32_t bitbuf;
    int bitcnt;
} inf_state;

typedef struct {
    int count[INF_MAXBITS + 1];
    int symbol[INF_FIXLCODES];
} inf_huffman;

static int inf_bits(inf_state *s, int need)
{
    uint32_t val = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->inpos >= s->inlen) {
            return -1;
        }
        val |= (uint32_t)s->in[s->inpos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = val >> need;
    s->bitcnt -= need;
    return (int)(val & ((1u << need) - 1u));
}

static int inf_construct(inf_huffman *h, const int *lengths, int n)
{
    int symbol, len, left;
    int offs[INF_MAXBITS + 1];

    for (len = 0; len <= INF_MAXBITS; len++) {
        h->count[len] = 0;
    }
    for (symbol = 0; symbol < n; symbol++) {
        if (lengths[symbol] < 0 || lengths[symbol] > INF_MAXBITS) {
            return -1;
        }
        h->count[lengths[symbol]]++;
    }
    if (h->count[0] == n) {
        return 0; /* empty tree */
    }

    left = 1;
    for (len = 1; len <= INF_MAXBITS; len++) {
        left <<= 1;
        left -= h->count[len];
        if (left < 0) {
            return left; /* oversubscribed */
        }
    }

    offs[1] = 0;
    for (len = 1; len < INF_MAXBITS; len++) {
        offs[len + 1] = offs[len] + h->count[len];
    }

    for (symbol = 0; symbol < n; symbol++) {
        if (lengths[symbol] != 0) {
            h->symbol[offs[lengths[symbol]]++] = symbol;
        }
    }
    return left; /* 0 = complete, >0 = incomplete */
}

static int inf_decode(inf_state *s, const inf_huffman *h)
{
    int len, code, first, count, index;
    int bitbuf = (int)s->bitbuf;
    int left = s->bitcnt;

    code = first = index = 0;
    len = 1;
    for (;;) {
        while (left--) {
            code |= bitbuf & 1;
            bitbuf >>= 1;
            count = h->count[len];
            if (code - count < first) {
                s->bitbuf = (uint32_t)bitbuf;
                s->bitcnt = (s->bitcnt - len) & 7;
                return h->symbol[index + (code - first)];
            }
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
            len++;
            if (len > INF_MAXBITS) {
                return -1;
            }
        }
        left = (INF_MAXBITS + 1) - len;
        if (left == 0) {
            break;
        }
        if (s->inpos >= s->inlen) {
            return -1;
        }
        bitbuf = s->in[s->inpos++];
        if (left > 8) {
            left = 8;
        }
    }
    return -1;
}

static int inf_stored(inf_state *s)
{
    uint32_t len, nlen;

    s->bitbuf = 0;
    s->bitcnt = 0;

    if (s->inpos + 4 > s->inlen) {
        return -1;
    }
    len = (uint32_t)s->in[s->inpos] | ((uint32_t)s->in[s->inpos + 1] << 8);
    nlen = (uint32_t)s->in[s->inpos + 2] | ((uint32_t)s->in[s->inpos + 3] << 8);
    s->inpos += 4;

    if ((len ^ 0xffffu) != nlen) {
        return -1;
    }
    if (s->inpos + len > s->inlen || s->outpos + len > s->outlen) {
        return -1;
    }
    if (len > 0) {
        memcpy(s->out + s->outpos, s->in + s->inpos, len);
        s->inpos += len;
        s->outpos += len;
    }
    return 0;
}

static int inf_codes(inf_state *s, const inf_huffman *lencode, const inf_huffman *distcode)
{
    static const int lens[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static const int lext[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static const int dists[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193,
        12289, 16385, 24577
    };
    static const int dext[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };

    for (;;) {
        int symbol = inf_decode(s, lencode);
        if (symbol < 0) {
            return -1;
        }
        if (symbol < 256) {
            if (s->outpos >= s->outlen) {
                return -1;
            }
            s->out[s->outpos++] = (uint8_t)symbol;
        } else if (symbol == 256) {
            return 0; /* end of block */
        } else {
            int extra, len, dist, i;
            symbol -= 257;
            if (symbol >= 29) {
                return -1;
            }
            extra = inf_bits(s, lext[symbol]);
            if (extra < 0) {
                return -1;
            }
            len = lens[symbol] + extra;

            symbol = inf_decode(s, distcode);
            if (symbol < 0 || symbol >= 30) {
                return -1;
            }
            extra = inf_bits(s, dext[symbol]);
            if (extra < 0) {
                return -1;
            }
            dist = dists[symbol] + extra;

            if ((size_t)dist > s->outpos || s->outpos + (size_t)len > s->outlen) {
                return -1;
            }
            for (i = 0; i < len; i++) {
                s->out[s->outpos] = s->out[s->outpos - (size_t)dist];
                s->outpos++;
            }
        }
    }
}

static int inf_fixed(inf_state *s)
{
    static int virgin = 1;
    static inf_huffman lencode, distcode;

    if (virgin) {
        int symbol;
        int lengths[INF_FIXLCODES];
        for (symbol = 0; symbol < 144; symbol++) lengths[symbol] = 8;
        for (; symbol < 256; symbol++)           lengths[symbol] = 9;
        for (; symbol < 280; symbol++)           lengths[symbol] = 7;
        for (; symbol < INF_FIXLCODES; symbol++) lengths[symbol] = 8;
        inf_construct(&lencode, lengths, INF_FIXLCODES);

        for (symbol = 0; symbol < INF_MAXDCODES; symbol++) lengths[symbol] = 5;
        inf_construct(&distcode, lengths, INF_MAXDCODES);
        virgin = 0;
    }
    return inf_codes(s, &lencode, &distcode);
}

static int inf_dynamic(inf_state *s)
{
    static const int order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };
    int nlen, ndist, ncode, index, err;
    int lengths[INF_MAXCODES];
    inf_huffman lencode, distcode;

    nlen = inf_bits(s, 5);
    ndist = inf_bits(s, 5);
    ncode = inf_bits(s, 4);
    if (nlen < 0 || ndist < 0 || ncode < 0) {
        return -1;
    }
    nlen += 257;
    ndist += 1;
    ncode += 4;
    if (nlen > INF_MAXLCODES || ndist > INF_MAXDCODES) {
        return -1;
    }

    for (index = 0; index < ncode; index++) {
        int v = inf_bits(s, 3);
        if (v < 0) {
            return -1;
        }
        lengths[order[index]] = v;
    }
    for (; index < 19; index++) {
        lengths[order[index]] = 0;
    }

    err = inf_construct(&lencode, lengths, 19);
    if (err != 0) {
        return -1;
    }

    index = 0;
    while (index < nlen + ndist) {
        int symbol = inf_decode(s, &lencode);
        if (symbol < 0) {
            return -1;
        }
        if (symbol < 16) {
            lengths[index++] = symbol;
        } else {
            int len = 0;
            int rep;
            if (symbol == 16) {
                if (index == 0) {
                    return -1;
                }
                len = lengths[index - 1];
                rep = inf_bits(s, 2);
                if (rep < 0) {
                    return -1;
                }
                rep += 3;
            } else if (symbol == 17) {
                rep = inf_bits(s, 3);
                if (rep < 0) {
                    return -1;
                }
                rep += 3;
            } else {
                rep = inf_bits(s, 7);
                if (rep < 0) {
                    return -1;
                }
                rep += 11;
            }
            if (index + rep > nlen + ndist) {
                return -1;
            }
            while (rep--) {
                lengths[index++] = len;
            }
        }
    }

    if (lengths[256] == 0) {
        return -1; /* missing end-of-block symbol */
    }

    err = inf_construct(&lencode, lengths, nlen);
    if (err < 0 || (err > 0 && nlen != lencode.count[0] + lencode.count[1])) {
        return -1;
    }

    err = inf_construct(&distcode, lengths + nlen, ndist);
    if (err < 0 || (err > 0 && ndist != distcode.count[0] + distcode.count[1])) {
        return -1;
    }

    return inf_codes(s, &lencode, &distcode);
}

static int inflate_raw(const uint8_t *in, size_t inlen, uint8_t *out, size_t outlen)
{
    inf_state s;
    int last, type, err;

    s.in = in;
    s.inlen = inlen;
    s.inpos = 0;
    s.out = out;
    s.outlen = outlen;
    s.outpos = 0;
    s.bitbuf = 0;
    s.bitcnt = 0;

    do {
        last = inf_bits(&s, 1);
        type = inf_bits(&s, 2);
        if (last < 0 || type < 0) {
            return -1;
        }
        switch (type) {
            case 0: err = inf_stored(&s);  break;
            case 1: err = inf_fixed(&s);   break;
            case 2: err = inf_dynamic(&s); break;
            default: return -1;
        }
        if (err != 0) {
            return -1;
        }
    } while (!last);

    return (s.outpos == outlen) ? 0 : -1;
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
