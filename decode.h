#ifndef DECODE_H
#define DECODE_H

#define DEC_OK            0
#define DEC_EINVAL      (-1)
#define DEC_EIO         (-2)
#define DEC_EBADFMT     (-3)
#define DEC_ECRC        (-4)
#define DEC_UNSUPPORTED (-5)
#define DEC_EMD5        (-6)   /* main 比较源文件/解压文件 MD5 失败时可用 */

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
 *
 * 解压时先把结果写入临时文件，并校验文件头保存的 CRC-32；CRC 通过后
 * 才重命名为 dst。压缩文件本身不保存 MD5，MD5 由 main 对源文件和解压
 * 结果分别调用 md5_file 后比较。
 *
 * CRC 不匹配返回 DEC_ECRC 且不生成 dst。
 */
int huf_decompress(const char *src, const char *dst);

#endif