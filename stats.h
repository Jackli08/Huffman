#ifndef STATS_H
#define STATS_H

#ifndef SYM_CNT
#define SYM_CNT 256
#endif

/*压缩模式*/ 
#define MODE_HUFFAMN 0
#define MODE_STORED 1 

// 分块频率统计
int stats_count(const char *path,unsigned long long freq[SYM_CNT]);

// 返回freq中>0的桶数
int stats_nonzero(const unsigned long long freq[SYM_CNT]);
// 边界处理
int decide_stored(int nonzero,unsigned long long raw_size,unsigned long long comp_size);

#endif