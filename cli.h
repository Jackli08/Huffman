#ifndef CLI_H
#define CLI_H

#include <stddef.h>

#define MODE_COMPRESS 0
#define MODE_DECOMPRESS 1
#define MODE_ADAPTIVE   2
#define MODE_PACK 3
#define MODE_EXTRACT 4
#define MODE_PACK_TREE 5
#define MODE_LIST 6

// 解析argv
int cli_parse(int argc,char **argv,int *mode,const char **in,const char **out);

// container命令的结果
typedef struct 
{
    int mode;
    const char *archive;
    const char *path2;
    const char *prefix;
    const char **srcs;
    char **names;
    size_t count;
}ArcCmd;
 
// 解析contaainer命令，成功返回0，参数错误返回-1
int cli_parse_arc(int argc,char **argv,ArcCmd *cmd);

// 释放cli_parse_arc的内存
void cli_arc_free(ArcCmd *cmd);

// 打印用法
void cli_usage(const char *prog);

#endif