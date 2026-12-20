#include <stdio.h>
#include <string.h>
#include <limits.h>
#include "decode.h"
#include "huffman.h"
#include "bitio.h"
#include "adaptive.h"

typedef struct {
    unsigned char flags;
    unsigned long long orig_size;
    unsigned int crc;
} HufHeader;

static unsigned long long read_u64le(const unsigned char *p)
{
    unsigned long long v = 0;
    int i;

    for (i = 7; i >= 0; i--) {
        v = (v << 8) | (unsigned long long)p[i];
    }
    return v;
}

static unsigned int read_u32le(const unsigned char *p)
{
    unsigned int v = 0;
    int i;

    for (i = 3; i >= 0; i--) {
        v = (v << 8) | (unsigned int)p[i];
    }
    return v;
}

static int read_varint(FILE *fp, unsigned long long *out)
{
    unsigned long long v = 0;
    int i;

    for (i = 0; i < 10; i++) {
        int c = fgetc(fp);

        if (c == EOF) {
            return ferror(fp) ? DEC_EIO : DEC_EBADFMT;
        }
        if (i == 9 && (c & 0x7F) > 1) {
            return DEC_EBADFMT;
        }

        v |= ((unsigned long long)(c & 0x7F)) << (7 * i);

        if ((c & 0x80) == 0) {
            *out = v;
            return DEC_OK;
        }
    }

    return DEC_EBADFMT;
}

static int read_freq_table(FILE *fp,
                           unsigned long long freq[SYM_CNT],
                           unsigned long long *sum)
{
    int lo;
    int hi;
    unsigned int n;
    unsigned int i;
    int prev = -1;

    memset(freq, 0, sizeof(unsigned long long) * SYM_CNT);
    *sum = 0;

    lo = fgetc(fp);
    hi = fgetc(fp);
    if (lo == EOF || hi == EOF) {
        return ferror(fp) ? DEC_EIO : DEC_EBADFMT;
    }

    n = (unsigned int)lo | ((unsigned int)hi << 8);
    if (n < 1 || n > SYM_CNT) {
        return DEC_EBADFMT;
    }

    for (i = 0; i < n; i++) {
        int sym = fgetc(fp);
        unsigned long long f;
        int rc;

        if (sym == EOF) {
            return ferror(fp) ? DEC_EIO : DEC_EBADFMT;
        }
        if (sym <= prev) {
            return DEC_EBADFMT;
        }

        rc = read_varint(fp, &f);
        if (rc != DEC_OK) {
            return rc;
        }
        if (f == 0) {
            return DEC_EBADFMT;
        }
        if (*sum > ULLONG_MAX - f) {
            return DEC_EBADFMT;
        }

        freq[sym] = f;
        *sum += f;
        prev = sym;
    }

    return DEC_OK;
}

static int copy_stored(FILE *in, FILE *out, unsigned long long size)
{
    unsigned char buf[8192];
    unsigned long long remaining = size;

    while (remaining > 0) {
        size_t want;
        size_t got;

        if (remaining > (unsigned long long)sizeof(buf)) {
            want = sizeof(buf);
        } else {
            want = (size_t)remaining;
        }

        got = fread(buf, 1, want, in);
        if (got != want) {
            return ferror(in) ? DEC_EIO : DEC_EBADFMT;
        }

        if (fwrite(buf, 1, got, out) != got) {
            return DEC_EIO;
        }

        remaining -= (unsigned long long)got;
    }

    return DEC_OK;
}

static int decode_tree(BitReader *br,
                       FILE *out,
                       const HufTree *t,
                       unsigned long long count)
{
    unsigned char buf[8192];
    size_t blen = 0;
    unsigned long long i;

    if (t->root < 0 || t->root >= t->n) {
        return DEC_EBADFMT;
    }

    for (i = 0; i < count; i++) {
        int node = t->root;

        if (t->nodes[node].left == -1) {
            /* 单符号退化：码长为 1，码字为 0 */
            int bit = br_get_bit(br);

            if (bit == BIO_EOF) {
                return br_error(br) ? DEC_EIO : DEC_EBADFMT;
            }
            if (bit != 0) {
                return DEC_EBADFMT;
            }
        } else {
            while (t->nodes[node].left != -1) {
                int bit = br_get_bit(br);

                if (bit == BIO_EOF) {
                    return br_error(br) ? DEC_EIO : DEC_EBADFMT;
                }

                if (bit == 0) {
                    node = t->nodes[node].left;
                } else {
                    node = t->nodes[node].right;
                }

                if (node < 0 || node >= t->n) {
                    return DEC_EBADFMT;
                }
            }
        }

        if (node < 0 || node >= SYM_CNT) {
            return DEC_EBADFMT;
        }

        buf[blen++] = (unsigned char)node;

        if (blen == sizeof(buf)) {
            if (fwrite(buf, 1, blen, out) != blen) {
                return DEC_EIO;
            }
            blen = 0;
        }
    }

    if (blen > 0) {
        if (fwrite(buf, 1, blen, out) != blen) {
            return DEC_EIO;
        }
    }

    return DEC_OK;
}

int huf_decompress(const char *src, const char *dst)
{
    FILE *in = NULL;
    FILE *out = NULL;
    unsigned char hdr[16];
    HufHeader h;
    int rc = DEC_OK;
    int out_created = 0;

    if (src == NULL || dst == NULL) {
        return DEC_EINVAL;
    }
    if (strcmp(src, dst) == 0) {
        return DEC_EINVAL;
    }

    in = fopen(src, "rb");
    if (in == NULL) {
        return DEC_EIO;
    }

    if (fread(hdr, 1, sizeof(hdr), in) != sizeof(hdr)) {
        rc = DEC_EBADFMT;
        goto done;
    }

    if (hdr[0] != 'H' || hdr[1] != 'F' ||
        hdr[2] != 0x01 ||
        (hdr[3] != 0x00 && hdr[3] != 0x01 && hdr[3] != 0x02)) {
        rc = DEC_EBADFMT;
        goto done;
    }

    h.flags = hdr[3];
    h.orig_size = read_u64le(hdr + 4);
    h.crc = read_u32le(hdr + 12);

    /*
     * TODO: CRC 校验等 C 的 crc32 模块到位后接入。
     */

    if (h.flags == 0x02) {
        int arc;

        fclose(in);
        in = NULL;

        arc = ahuf_decompress(src, dst);
        rc = (arc == HUF_OK) ? DEC_OK :
             (arc == HUF_EIO ? DEC_EIO : DEC_EBADFMT);
        goto done;
    }

    if (h.flags == 0x01) {
        out = fopen(dst, "wb");
        if (out == NULL) {
            rc = DEC_EIO;
            goto done;
        }
        out_created = 1;

        rc = copy_stored(in, out, h.orig_size);
        if (rc != DEC_OK) {
            goto done;
        }
    } else {
        unsigned long long freq[SYM_CNT];
        unsigned long long sum;
        HufTree tree;
        BitReader br;

        rc = read_freq_table(in, freq, &sum);
        if (rc != DEC_OK) {
            goto done;
        }
        if (sum != h.orig_size) {
            rc = DEC_EBADFMT;
            goto done;
        }

        if (huf_build(freq, &tree) != HUF_OK) {
            rc = DEC_EBADFMT;
            goto done;
        }

        out = fopen(dst, "wb");
        if (out == NULL) {
            rc = DEC_EIO;
            goto done;
        }
        out_created = 1;

        if (br_init(&br, in) != BIO_OK) {
            rc = DEC_EBADFMT;
            goto done;
        }

        rc = decode_tree(&br, out, &tree, h.orig_size);
        if (rc != DEC_OK) {
            goto done;
        }
    }

    if (fclose(out) != 0) {
        out = NULL;
        rc = DEC_EIO;
        goto done;
    }
    out = NULL;

done:
    if (out != NULL) {
        fclose(out);
    }
    if (in != NULL) {
        fclose(in);
    }

    if (rc != DEC_OK && out_created) {
        remove(dst);
    }

    return rc;
}