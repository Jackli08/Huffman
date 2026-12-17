#include "adaptive.h"

void ahuf_init(ADTree *t)
{
    if(!t){
        return ;
    }

    t->n = 1;
    t->root = 0;
    t->nodes[0].weight = 0;
    t->nodes[0].order = 1;
    t->nodes[0].parent = t->nodes[0].left = t->nodes[0].right = t->nodes[0].sym = -1;
    for(int i=0; i<SYM_CNT; i++){
        t->leaf[i] = -1;
    }
}

static int ahuf_code(const ADTree *t, int node, unsigned char *out)
{
    int cur = node;
    int len = 0;

    while(t->nodes[cur].parent != -1){
        int p = t->nodes[cur].parent;

        if(t->nodes[p].left == cur){
            out[len] = 0;
        }
        else{
            out[len] = 1;
        }
        len ++;
        cur = p;
    }
    for (int i = 0, j = len - 1; i < j; i++, j--) {
        int temp = out[i];

        out[i] = out[j];
        out[j] = temp;
    }

    return len;
}