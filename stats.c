#include "stats.h"
#include <stdio.h>

int stats_count(const char *path,unsigned long long freq[SYM_CNT])
{
    FILE *fp=fopen(path,"rb");
    unsigned char buf[4096];
    size_t n,i;
    if(fp==NULL)
    {
        return -1;
    }
    for(i=0;i<SYM_CNT;i++)
    {
        freq[i]=0;
    }
    while((n=fread(buf,1,sizeof(buf),fp))>0)
    {
        for(i=0;i<n;i++)
        {
            freq[buf[i]]++;
        }
    }
    if(ferror(fp))
    {
        fclose(fp);
        return -1;
    }
    fclose(fp);
    return 0;
}

int stats_nonzero(const unsigned long long freq[SYM_CNT])
{
    int i,cnt=0;
    for(i=0;i<SYM_CNT;i++)
    {
        if(freq[i]>0)
        {
            cnt++;
        }
    }
    return cnt;
}

int decide_stored(int nonzero,unsigned long long raw_size,unsigned long long comp_size)
{
    if(nonzero==0)
    {
        return MODE_STORED;
    }
    if(nonzero==1)
    {
        return MODE_STORED;
    }
    if(raw_size<comp_size)
    {
        return MODE_STORED;
    }
    else
    {
        return MODE_HUFFAMN;
    }

}