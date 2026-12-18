#include "adaptive.h"
#include "bitio.h"

static void swap(int *a, int *b)
{
    int t;

    t = *a;
    *a = *b;
    *b = t;
}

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
        unsigned char temp = out[i];

        out[i] = out[j];
        out[j] = temp;
    }

    return len;
}

static int ahuf_is_ancester(const ADTree *t, int x, int y)
{
    if(x == y){
        return 1;
    }
    int flag = 0;
    while(t->nodes[y].parent != x){
        if(t->nodes[y].parent == -1){
            flag = 1;
            break;
        }
        y = t->nodes[y].parent;
    }
    if(flag){
        return 0;
    }
    else{
        return 1;
    }
}

static void ahuf_swap(ADTree *t, int a, int b)
{
    int pa, pb;

    pa = t->nodes[a].parent ; pb = t->nodes[b].parent;
    if(pa == pb){
        swap(&t->nodes[pa].left, &t->nodes[pa].right);
    }
    else{
        if(pa == -1){
            t->root = b;
        }
        else if(t->nodes[pa].left == a){
            t->nodes[pa].left = b;
        }
        else{
            t->nodes[pa].right = b;
        }
        if(pb == -1){
            t->root = a;
        }
        else if(t->nodes[pb].left == b){
            t->nodes[pb].left = a;
        }
        else{
            t->nodes[pb].right = a;
        }
        t->nodes[a].parent = pb;
        t->nodes[b].parent = pa;
    }
    swap(&t->nodes[a].order, &t->nodes[b].order);
}

static void ahuf_update(ADTree *t, int node)
{
    while(node != -1){
        int leader = node;

        for(int i=0; i<t->n; i++){
            if(t->nodes[i].weight == t->nodes[node].weight 
                && t->nodes[i].order > t->nodes[leader].order 
                && !ahuf_is_ancester(t, i, node)){
                    leader = i;
                }
            }
        if(leader != node){
            ahuf_swap(t, node, leader);
        }
        t->nodes[node].weight ++;
        node = t->nodes[node].parent;
    }
}

static void ahuf_split(ADTree *t, int sym)
{
    int I, S, P;

    I = t->n ; S = t->n + 1;
    t->n += 2;
    for(int i=1; i<I; i++){
        t->nodes[i].order += 2;
    }
    t->nodes[I].order = 3 ; t->nodes[S].order = 2;
    P = t->nodes[0].parent;
    t->nodes[I].weight = t->nodes[S].weight = 0;
    t->nodes[I].sym = -1;
    t->nodes[I].parent = P;
    t->nodes[I].left = 0;
    t->nodes[I].right = S;
    t->nodes[S].sym = sym;
    t->nodes[S].parent = I;
    t->nodes[S].left = t->nodes[S].right = -1;
    t->nodes[0].parent = I;
    if(P == -1){
        t->root = I;
    }
    else{
        if(t->nodes[P].left == 0){
            t->nodes[P].left = I;
        }
        else{
            t->nodes[P].right = I;
        }
    }
    t->leaf[sym] = S;
    ahuf_update(t, S);
}

static void ahuf_put_symbol(ADTree *t, int sym, BitWriter *bw)
{
    unsigned char buf[2 * SYM_CNT + 1];
    int len;

    if(t->leaf[sym] != -1){
        len = ahuf_code(t, t->leaf[sym], buf);
        for(int i=0; i<len; i++){
            bw_put_bit(bw, buf[i]);
        }
        ahuf_update(t, t->leaf[sym]);
    }
    else{
        len = ahuf_code(t, 0, buf);
        for(int i=0; i<len; i++){
            bw_put_bit(bw, buf[i]);
        }
        for(int i=7; i>=0; i--){
            bw_put_bit(bw, sym >> i & 1);
        }
        ahuf_split(t, sym);
    }
}