#ifndef DECODE_H
#define DECODE_H

#define DEC_OK            0
#define DEC_EINVAL      (-1)
#define DEC_EIO         (-2)
#define DEC_EBADFMT     (-3)
#define DEC_ECRC        (-4)
#define DEC_UNSUPPORTED (-5)

int huf_decompress(const char *src, const char *dst);

#endif