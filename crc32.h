#ifndef CRC32_H
#define CRC32_H

#include <stddef.h>

// 增量更新，返回新的crc
unsigned int crc32_update(unsigned int crc,const unsigned char*buf,size_t n);

// 算整个文件的CRC32，无法打开返回0
unsigned int crc32_file(const char *path);

#endif