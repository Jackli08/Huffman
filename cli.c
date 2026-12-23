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
        *mode= MODE_DECOMPRESS;
    }
    else if (strcmp(argv[1],"-a")==0)
    {
        *mode= MODE_ADAPTIVE;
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
    printf("usage:\n");
    printf("%s -c <in> <out> compress\n",prog);
    printf("%s -d <in> <out> decompress\n",prog);
    printf("%s -a <in> <out> adaptive Huffman compress\n",prog);
}