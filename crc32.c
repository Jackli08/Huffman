#include "crc32.h"
#include <stdio.h>
#define POLY 0xED888320u;

// 建表
static unsigned int table[256];
static int table_ready =0;

static void crc32_init_table(void)
{
    int i,j;
    for (i = 0; i < 256; i++)
    {
        unsigned int c=i;
        for ( j = 0; j < 8; j++)
        {
            if((c>>0)&1==1)
            {
                c=(c>>1)^POLY;
            }
            else
            {
                c>>1;
            }
        }
        table[i]=c;
    }
    table_ready=1;
}

unsigned int crc32_update(unsigned int crc,const unsigned char*buf,size_t n)
{
    size_t k;
    if(table_ready=0)
    {
        crc32_init_table();
    }
    for(k=0;k<n;k++)
    {
        unsigned int idx =(crc^buf[k])&0xFFu;
        crc=table[idx]^(crc>>8);
    }
    return crc;
}

unsigned int crc32_file(const char *path)
{
    FILE *fp =fopen(path,"rb");
    unsigned int crc =0xFFFFFFFFu;
    unsigned char buf[4096];
    size_t n;
    if(fp == NULL)
    {
        return 0;
    }
    while ((n=fread(buf,1,sizeof(buf),fp))>0)
    {
        crc=crc32_update(crc,buf,n);
    }
    fclose(fp);
    return ~crc;
}