#ifndef MD5_H
#define MD5_H
#include<stddef.h>

#define MD5_OK 0
#define MD5_EIO (-1)

typedef struct{
    unsigned int state[4];
    unsigned long long len;
    unsigned char buf[64];
    int buflen;
}MD5Ctx;

void md5_init(MD5Ctx *ctx);
void md5_update(MD5Ctx *ctx, const unsigned char *data, size_t len);
void md5_final(MD5Ctx *ctx, unsigned char out[16]);
int md5_file(const char *path, unsigned char out[16]);

#endif