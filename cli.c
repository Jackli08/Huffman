#include "cli.h"
#include <stdio.h>
#include <stdlib.h>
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

static char *base_name(const char *path)
{
    const char *p = path;
    const char *last = path;
    size_t len;
    char *res;
    while (*p != '\0') 
    {
        if (*p == '/' || *p == '\\') last = p + 1;
        p++;
    }
    len = strlen(last);
    res = (char *)malloc(len + 1);
    if (res != NULL) memcpy(res, last, len + 1);
    return res;
}

int cli_parse_arc(int argc,char **argv,ArcCmd *cmd)
{
    size_t i;
    if(argc<3||cmd==NULL)
    {
        return -1;
    }
    memset (cmd,0,sizeof(*cmd));
    cmd->archive=argv[2];
    if(strcmp(argv[1],"-p")==0)
    {
        if(argc<4)
        {
            return -1;
        }
        cmd->mode=MODE_PACK;
        cmd->count=(size_t)(argc-3);
        cmd->srcs=(const char **)calloc(cmd->count,sizeof(char*));
        cmd->names=(char **)calloc(cmd->count,sizeof(char*));
        if (cmd->srcs == NULL || cmd->names == NULL) 
        {
            cli_arc_free(cmd);
            return -1;
        }
        for (i = 0; i < cmd->count; i++) 
        {
            cmd->srcs[i] = argv[3 + i];
            cmd->names[i] = base_name(argv[3 + i]);
            if (cmd->names[i] == NULL) 
            {
                cli_arc_free(cmd);
                return -1;
            }
        }
        return 0;
    }
    if (strcmp(argv[1], "-t") == 0) 
    {
        if (argc != 4 && argc != 5) 
        {
            return -1;
        }
        cmd->mode = MODE_PACK_TREE;
        cmd->path2 = argv[3];
        cmd->prefix = (argc == 5) ? argv[4] : NULL;
        return 0;
    }
    if(strcmp(argv[1],"-x") == 0)
    {
        if(argc != 4)
        {
            return -1;
        }
        cmd-> mode =MODE_EXTRACT;
        cmd-> path2 =argv[3];
        return 0;
    }
    if (strcmp(argv[1],"-1") == 0)
    {
        if(argc != 3)
        {
            return -1;
        }
        cmd -> mode =MODE_LIST;
        return 0;
    }
    return -1;
}

void cli_arc_free(ArcCmd *cmd)
{
    size_t i;
    if(cmd == NULL)
    {
        return;
    }
    if(cmd->names != NULL)
    {
        for(i = 0;i< cmd->count;i++)
        {
            free(cmd->names[i]);
        }
        free(cmd->names);
    }
    free(cmd->srcs);
    cmd->names =NULL;
    cmd->srcs=NULL;
    cmd->count=0;
}

void cli_usage(const char *prog)
{
    printf("usage:\n");
    printf("%s -c <in> <out>            compress\n",prog);
    printf("%s -d <in> <out>[md5]       decompress (optional md5 check)\n", prog);
    printf("%s -a <in> <out>            adaptive Huffman compress\n",prog);
    printf("%s -p <arc> <src1> <src2..> pack files into archieve\n",prog);
    printf("%s -t <arc> <dir>[prefix]   pack directory tree\n",prog);
    printf("%s -x <arc> <out_dir>       extract archieve\n",prog);
    printf("%s -1 <arc>                 list archieve\n",prog);
    printf("%s -v <file1> <file2>       compare md5 of two files\n", prog);
}