#include "cli.h"
#include <stdio.h>
#include <string.h>

int cli_parse(int argc,char **argv,int *mode,const char **in,const char **out)
{
    if(argc!=4)
    {
        return -1;
    }
    if(strcmp(argv[1],"-c")==0)
    {
        *mode= MODE_COMPRESS;
    }
    else if (strcmp(argv[1],"-d")==0)
    {
        *mode= MODE_DECOMRESS;
    }
    else
    {
        return -1;
    }
    *in =argv[2];
    *out =argv[3];
    return 0;
}

void cli_usage(const char *prog)
{
    printf("用法：\n");
    printf("%s -c <输入文件> <输出文件> 压缩\n",prog);
    printf("%s -d <输入文件> <输出文件> 解压\n",prog);
}