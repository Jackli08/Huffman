#ifndef CLI_H
#define CLI_H

#define MODE_COMPRESS 0
#define MODE_DECOMPRESS 1
#define MODE_ADAPTIVE   2

// 解析argv
int cli_parse(int argc,char **argv,int *mode,const char **in,const char **out);

// 打印用法
void cli_usage(const char *prog);

#endif