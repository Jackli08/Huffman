#include "bitio.h"

static int bw_write_byte(BitWriter *w, unsigned char byte)
{
    if (fputc((int)byte, w->fp) == EOF) {
        w->error = 1;
        return BIO_EIO;
    }
    return BIO_OK;
}

int bw_init(BitWriter *w, FILE *fp)
{
    if (w == NULL || fp == NULL) {
        return BIO_EINVAL;
    }

    w->fp = fp;
    w->cur = 0;
    w->used = 0;
    w->total = 0;
    w->finished = 0;
    w->error = 0;

    return BIO_OK;
}

int bw_put_bit(BitWriter *w, int bit)
{
    int rc;

    if (w == NULL || w->fp == NULL) {
        return BIO_EINVAL;
    }
    if (bit != 0 && bit != 1) {
        return BIO_EINVAL;
    }
    if (w->finished) {
        return BIO_ESTATE;
    }
    if (w->error) {
        return BIO_EIO;
    }

    if (bit == 1) {
        w->cur |= (unsigned char)(1u << (7 - w->used));
    }

    w->used++;
    w->total++;

    if (w->used == 8) {
        rc = bw_write_byte(w, w->cur);
        if (rc != BIO_OK) {
            return rc;
        }
        w->cur = 0;
        w->used = 0;
    }

    return BIO_OK;
}

int bw_flush(BitWriter *w)
{
    int rc;

    if (w == NULL || w->fp == NULL) {
        return BIO_EINVAL;
    }
    if (w->error) {
        return BIO_EIO;
    }

    if (w->used > 0) {
        rc = bw_write_byte(w, w->cur);
        if (rc != BIO_OK) {
            return rc;
        }
        w->cur = 0;
        w->used = 0;
    }

    if (fflush(w->fp) != 0) {
        w->error = 1;
        return BIO_EIO;
    }

    return BIO_OK;
}

int bw_finish(BitWriter *w)
{
    int rc;

    if (w == NULL || w->fp == NULL) {
        return BIO_EINVAL;
    }
    if (w->finished) {
        return BIO_OK;
    }

    rc = bw_flush(w);
    if (rc != BIO_OK) {
        return rc;
    }

    w->finished = 1;
    return BIO_OK;

    
}

int br_init(BitReader *r, FILE *fp)
{
    if (r == NULL || fp == NULL) {
        return BIO_EINVAL;
    }

    r->fp = fp;
    r->cur = 0;
    r->left = 0;
    r->total = 0;
    r->eof = 0;
    r->error = 0;

    return BIO_OK;
}

int br_get_bit(BitReader *r)
{
    int ch;

    if (r == NULL || r->fp == NULL) {
        return BIO_EOF;
    }
    if (r->error) {
        return BIO_EOF;
    }

    if (r->left == 0) {
        ch = fgetc(r->fp);
        if (ch == EOF) {
            if (ferror(r->fp)) {
                r->error = 1;
            } else {
                r->eof = 1;
            }
            return BIO_EOF;
        }

        r->cur = (unsigned char)ch;
        r->left = 8;
    }

    r->left--;
    r->total++;
    return (r->cur >> r->left) & 1;
}

int br_error(const BitReader *r)
{
    if (r == NULL) {
        return 1;
    }
    return r->error;
}