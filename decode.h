#ifndef DECODE_H
#define DECODE_H

#define DEC_OK            0
#define DEC_EINVAL      (-1)
#define DEC_EIO         (-2)
#define DEC_EBADFMT     (-3)
#define DEC_ECRC        (-4)
#define DEC_UNSUPPORTED (-5)

/* 压缩文件头 flags 字段的取值 */
#define DEC_HUF_STATIC    0x00
#define DEC_HUF_STORED    0x01
#define DEC_HUF_ADAPTIVE  0x02

/*
 * 统一解压入口：
 *   flags=0x00  静态 Huffman
 *   flags=0x01  STORED 原样存储
 *   flags=0x02  自适应 Huffman
 *
 * flags=0x02 时由 decode.c 转交 adaptive.c 的 ahuf_decompress 处理。
 */
int huf_decompress(const char *src, const char *dst);

#endif