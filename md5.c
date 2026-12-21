#include<stdio.h>
#include "md5.h"

void md5_init(MD5Ctx *ctx){
    ctx->state[0] = 0x67452301;
    ctx->state[1] = 0xEFCDAB89;
    ctx->state[2] = 0x98BADCFE;
    ctx->state[3] = 0x10325476;
    ctx->len = 0;
    ctx->buflen = 0;
}

static const unsigned int K[64] = {
    0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu,
    0xf57c0fafu, 0x4787c62au, 0xa8304613u, 0xfd469501u,
    0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu,
    0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u,
    0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau,
    0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
    0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu,
    0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au,
    0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu,
    0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
    0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u,
    0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
    0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u,
    0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
    0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u,
    0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u
};

static const unsigned int s[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

static unsigned int rotl(unsigned int v, int n)
{
    return (v << n) | (v >> (32 - n));
}

static void md5_transform(MD5Ctx *ctx, const unsigned char block[64]){
    unsigned int M[16];
    unsigned int a, b, c, d;
    a = ctx->state[0];
    b = ctx->state[1];
    c = ctx->state[2];
    d = ctx->state[3];

    for(int i=0; i<16; i++){
        M[i] = (unsigned int)block[4 * i] | (unsigned int)block[4 * i + 1] << 8 | 
                (unsigned int)block[4 * i + 2] << 16 | 
                (unsigned int)block[4 * i + 3] << 24;
    }
    for(int i=0; i<64; i++){
        unsigned int f, t;
        int g;

        if(i < 16){
            f = (b & c) | (~b & d);
            g = i;
        }
        else if(i < 32){
            f = (d & b) | (~d & c);
            g = (5 * i + 1) % 16;
        }
        else if(i < 48){
            f = b ^ c ^ d;
            g = (3 * i + 5) % 16;
        }
        else{
            f = c ^ (b | ~d);
            g = (7 * i) % 16;
        }
        t = a + f + K[i] + M[g];
        t = rotl(t, s[i]);
        t += b;
        a = d ; d = c ; c = b ; b = t;
    }
    ctx->state[0] += a ; ctx->state[1] += b ; ctx->state[2] += c ; ctx->state[3] += d;
}

void md5_update(MD5Ctx *ctx, const unsigned char *data, size_t len)
{
    for(size_t i=0; i<len; i++){
        ctx->buf[ctx->buflen] = data[i];
        ctx->buflen ++;
        if(ctx->buflen == 64){
            md5_transform(ctx, ctx->buf);
            ctx->buflen = 0;    
        }
    }
    ctx->len += len;
}

void md5_final(MD5Ctx *ctx, unsigned char out[16])
{
    unsigned long long bitlen = ctx->len * 8;
    unsigned char one = 0x80;
    unsigned char zero = 0;
    unsigned char tmp[8];
    
    md5_update(ctx, &one, 1);
    while(ctx->buflen != 56){
        md5_update(ctx, &zero, 1);
    }
    for(int i=0; i<8; i++){
        tmp[i] = (bitlen >> (8 * i)) & 0xFF;
    }
    md5_update(ctx, tmp, 8);
    for(unsigned int i=0; i<4; i++){
        for(unsigned int j=0; j<4; j++){
            out[4 * i + j] = (ctx->state[i] >> (8 *j )) & 0xFF;
        }
    }
}

int md5_file(const char *path, unsigned char out[16])
{
    FILE *fp = fopen(path, "rb");

    if(!fp){
        return MD5_EIO;
    }

    MD5Ctx ctx;
    size_t n;
    unsigned char buf[4096];

    md5_init(&ctx);
    while((n = fread(buf, 1, sizeof(buf), fp)) > 0){
        md5_update(&ctx, buf, n);
    }
    if(ferror(fp) != 0){
        fclose(fp);
        return MD5_EIO;
    }
    else{
        fclose(fp);
        md5_final(&ctx, out);
        return MD5_OK;
    }
}
