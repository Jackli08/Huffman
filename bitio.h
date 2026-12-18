#ifndef BITIO_H
#define BITIO_H

#include <stdio.h>

#define BIO_OK       0
#define BIO_EOF     (-1)
#define BIO_EINVAL  (-2)
#define BIO_EIO     (-3)
#define BIO_ESTATE  (-4)

typedef struct {
    FILE *fp;
    unsigned char cur;
    int used;                 /* cur 中已经使用的位数，0..7 */
    unsigned long long total; /* 有效位数，不包含末尾填充位 */
    int finished;
    int error;
} BitWriter;

typedef struct {
    FILE *fp;
    unsigned char cur;
    int left;                 /* cur 中剩余未读位数，0..8 */
    unsigned long long total; /* 已读取的位数 */
    int eof;
    int error;
} BitReader;

int bw_init(BitWriter *w, FILE *fp);
int bw_put_bit(BitWriter *w, int bit);
int bw_flush(BitWriter *w);
int bw_finish(BitWriter *w);

int br_init(BitReader *r, FILE *fp);
int br_get_bit(BitReader *r);
int br_error(const BitReader *r);

#endif