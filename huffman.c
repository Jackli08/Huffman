#include "huffman.h"
#include "bitio.h"
#include "crc32.h"
#include "md5.h"
#include "stats.h"
#include<stdio.h>
#include<string.h>
#include<stdlib.h>

static int huf_less(int a, int b, const HufTree *t)  // 若 a < b 则返回 1
{
    if(t->nodes[a].freq != t->nodes[b].freq){
        return t->nodes[a].freq < t->nodes[b].freq;
    }
    else{
        return t->nodes[a].min_sym < t->nodes[b].min_sym;
    }
}

static void swap(int *a, int *b)
{
    int t;

    t = *a;
    *a = *b;
    *b = t;
}

static int min(int a, int b){
    if(a < b){
        return a;
    }
    else{
        return b;
    }
}

static void heap_push(int *heap, int *sz, const HufTree *t, int idx)
{
    heap[*sz] = idx;
    (*sz) ++;
    int i = *sz - 1;

    while(i > 0 && huf_less(heap[i], heap[(i - 1) / 2], t)){
        swap(&heap[i], &heap[(i - 1) / 2]);
        i = (i - 1) / 2;
    }
}

static int heap_pop(int *heap, int *sz, const HufTree *t)
{
    int ret, i, min, left;

    ret = heap[0];
    i = 0;
    (*sz) --;
    if(*sz > 0){
        heap[0] = heap[*sz];
    }
    while(1){
        left = 2 * i + 1;
        if(left >= *sz){
            break;
        }
        min = left;
        if(left + 1 < *sz && huf_less(heap[left + 1], heap[left], t)){
            min = left + 1;
        }
        if(huf_less(heap[min], heap[i], t)){
            swap(&heap[min], &heap[i]);
            i = min;
        }
        else{
            break;
        }
    }

    return ret;
}

int huf_build(const unsigned long long freq[SYM_CNT], HufTree *t)
{
    if (freq == NULL || !t){
        return HUF_EINVAL;
    }

    t->n = SYM_CNT ; t->root = -1;
    for(int i=0; i<SYM_CNT; i++){
        t->nodes[i].freq = freq[i];
        t->nodes[i].left = t->nodes[i].right = -1;
        t->nodes[i].min_sym = i;
    }

    int heap[SYM_CNT], sz = 0;
    for(int i=0; i<SYM_CNT; i++){
        if(t->nodes[i].freq > 0){
            heap_push(heap, &sz, t, i);
        }
    }

    while(sz > 1){
        int a, b, c;

        a = heap_pop(heap, &sz, t);
        b = heap_pop(heap, &sz, t);
        c = t->n;
        t->nodes[c].freq = t->nodes[a].freq + t->nodes[b].freq;
        t->nodes[c].left = a;   // 小者置左
        t->nodes[c].right = b;
        t->nodes[c].min_sym = min(t->nodes[a].min_sym, t->nodes[b].min_sym);
        t->n = t->n + 1;
        heap_push(heap, &sz, t, c);
    }

    if(sz == 0){
        return HUF_ENOSYM;
    }
    else{
        t->root = heap[0];
        return HUF_OK;
    }
}

static void walk(HufTree *t, int node, unsigned char *buf, int depth)
{
    if(t->nodes[node].left == -1){
        t->code_len[node] = depth;
        for(int i=0; i<depth; i++){
            if(buf[i]){
                t->code[node][i>>3] |= 1 << (7-(i&7));
            }
        }
        return;
    }
    buf[depth] = 0;
    walk(t, t->nodes[node].left, buf, depth + 1);
    buf[depth] = 1;
    walk(t, t->nodes[node].right, buf, depth + 1);
}

int huf_gen_codes(HufTree *t)
{
    if(!t){
        return HUF_EINVAL;
    }
    if(t->root < 0){
        return HUF_EINVAL;
    }
    if(t->root >= t->n){
        return HUF_EINVAL;
    }

    for(int i=0; i<SYM_CNT; i++){
        t->code_len[i] = 0;
        for(int j=0; j<32; j++){
            t->code[i][j] = 0;
        }
    }

    if(t->root < SYM_CNT){
        int s = t->root;
        t->code_len[s] = 1;
        t->code[s][0] = 0;
        return HUF_OK;
    }

    unsigned char buf[256];
    walk(t, t->root, buf, 0);
    return HUF_OK;
}

static int varint_len(unsigned long long v)     //返回 v 写成 varint 占用字节数
{
    if(v == 0){
        return 1;
    }
    else{
        int cnt = 0;

        while(v > 0){
            v = v >> 7;
            cnt ++;
        }

        return cnt;
    }
}

static void put_u64le(FILE *fp, unsigned long long v)
{
    for(int i=0; i<8; i++){
        fputc(v & 0xFF, fp);
        v = v >> 8;
    }
}

static void put_u32le(FILE *fp, unsigned int v)
{
    for(int i=0; i<4; i++){
        fputc(v & 0xFF, fp);
        v = v >> 8;
    }
}

static void put_u16le(FILE *fp, unsigned int v)
{
    for(int i=0; i<2; i++){
        fputc(v & 0xFF, fp);
        v = v >> 8;
    }
}

static void put_varint(FILE *fp, unsigned long long v)
{
    while(v >= 128){
        fputc((v & 0x7F) | 0x80, fp);
        v = v >> 7;
    }
    fputc(v, fp);
}

int huf_compress(const char *src, const char *dst)
{
    unsigned long long s, total = 0, table = 0;
    unsigned long long freq[SYM_CNT] = {0};
    unsigned char buf[8192], digest[16];
    unsigned int crc = 0xFFFFFFFFu;
    int r, N, stored;
    FILE *in, *fp;
    MD5Ctx md5;
    size_t got;
    HufTree t;
    
    if(!src || !dst || strcmp(src, dst) == 0){
        return HUF_EINVAL;
    }
    if(stats_count(src, freq) != 0){
        return HUF_EIO;
    }
    for(s=0; s<SYM_CNT; s++){
        total += freq[s];
    }
    r = huf_build(freq, &t);
    N = 0;
    for(int i=0; i<SYM_CNT; i++){
        if(freq[i] > 0){
            N ++;
            table += 1 + varint_len(freq[i]);
        }
    }
    if(r == HUF_OK){
        unsigned long long bits, comp_size, stored_size;

        bits = 0;
        r = huf_gen_codes(&t);
        if(r != HUF_OK){
            return HUF_EIO;
        }
        for(int i=0; i<SYM_CNT; i++){
            bits += freq[i] * (unsigned long long)t.code_len[i];
        }
        comp_size = 16 + 2 + table + (bits + 7) / 8;
        stored_size = 16 + total;
        stored = comp_size >= stored_size;
    }
    else if(r == HUF_ENOSYM){
        stored = 1;
    }
    else{
        return HUF_EIO;
    }
    if((in = fopen(src, "rb")) == NULL){
        return HUF_EIO;
    }
    if((fp = fopen(dst, "wb")) == NULL){
        fclose(in);
        return HUF_EIO;
    }
    
    unsigned char zero[16] = {0};
    BitWriter bw;
    
    if(fwrite(zero, 1, 16, fp) != 16){
        fclose(fp);
        fclose(in);
        remove(dst);
        return HUF_EIO;
    }
    md5_init(&md5);
    if(stored){
        while((got = fread(buf, 1, sizeof(buf), in))> 0){
            if(fwrite(buf, 1, got, fp) != got){
                fclose(fp);
                fclose(in);
                remove(dst);
                return HUF_EIO;
            }
            crc = crc32_update(crc, buf, got);
            md5_update(&md5, buf, got);
        }
        if(ferror(in)){
            fclose(fp);
            fclose(in);
            remove(dst);
            return HUF_EIO;
        }
    }
    else{
        put_u16le(fp, N);
        for(s=0; s<SYM_CNT; s++){
            if(freq[s] > 0){
                fputc((int)s, fp);
                put_varint(fp, freq[s]);
            }
        }
        bw_init(&bw, fp);
        while((got = fread(buf, 1, sizeof(buf), in)) > 0){
            for(size_t i=0; i<got; i++){
                unsigned char ch = buf[i];
                for(int j=0; j<t.code_len[ch]; j++){
                    unsigned int bit = (t.code[ch][j >> 3] >> (7 - (j & 7))) & 1;
                    bw_put_bit(&bw, bit);
                }
            }
            crc = crc32_update(crc, buf, got);
            md5_update(&md5, buf, got);
        }
        if(ferror(in)){
            fclose(fp);
            fclose(in);
            remove(dst);
            return HUF_EIO;
        }
        if(bw_finish(&bw) != BIO_OK){
            fclose(fp);
            fclose(in);
            remove(dst);
            return HUF_EIO;
        }
    }
    md5_final(&md5, digest);
    if(fwrite(digest, 1, 16, fp) != 16){
        fclose(fp);
        fclose(in);
        remove(dst);
        return HUF_EIO;
    }
    if(fseek(fp, 0, SEEK_SET) != 0){
        fclose(fp);
        fclose(in);
        remove(dst);
        return HUF_EIO;
    }
    fputc('H', fp);
    fputc('F', fp);
    fputc(0x01, fp);
    if(stored){
        fputc(0x01, fp);
    }
    else{
        fputc(0x00, fp);
    }
    put_u64le(fp, total);
    put_u32le(fp, ~crc);
    
    int rc = HUF_OK;

    if(ferror(fp)){
        rc = HUF_EIO;
    }
    if(fclose(fp) != 0){
        rc = HUF_EIO;
    }
    fclose(in);
    if(rc != HUF_OK){
        remove(dst);
        return rc;
    }
    return rc;
}
