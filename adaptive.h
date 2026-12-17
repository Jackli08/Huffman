/* adaptive.h —— 自适应哈夫曼  (自适应(FGK)树，动态编码/更新用)
* node[0] 恒为 NYT
* left == -1 就是叶子；是叶子且sym == -1 就是 NYT；sym 在 0-255 就是符号叶
* order 兄弟编号相邻，根最大
* 初始状态：
*   n = 1
*   root = 0
*   nodes[0].weight = 0
*   nodes[0].order = 1
*   nodes[0].parent = left = right = sym = -1
*   leaf[ ] = -1
*/

#ifndef ADAPTIVE_H
#define ADAPTIVE_H

#include "huffman.h"

typedef struct{
    unsigned long long weight;
    int parent;
    int left;
    int right;
    int sym;
    int order;
}ADNode;

typedef struct{
    ADNode nodes[2 * SYM_CNT + 1];
    int n;
    int root;
    int leaf[SYM_CNT];
}ADTree;

int ahuf_compress(const char *src, const char *dst);
int ahuf_decompress(const char *src, const char *dst);
void ahuf_init(ADTree *t);

#endif