#include "adaptive.h"
#include "bitio.h"
#include "md5.h"
#include "crc32.h"
#include<string.h>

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

static unsigned long long read_u64le(const unsigned char *p)
{
    unsigned long long v = 0;

    for(int i=7; i>=0; i--){
        v = (v << 8) | ((unsigned long long)p[i]);
    }

    return v;
}

static int ahuf_get_symbol(ADTree *t, BitReader *br)
{
    int node = t->root;

    while(t->nodes[node].left != -1){
        int b = br_get_bit(br);
        
        if(b == BIO_EOF){
            if(br_error(br)){
                return HUF_EIO;
            }
            else{
                return HUF_EINVAL;
            }
        }
        if(b == 0){
            node = t->nodes[node].left;
        }
        else{
            node = t->nodes[node].right;
        }
    }
    if(t->nodes[node].sym != -1){
        int sym = t->nodes[node].sym;
        
        ahuf_update(t, node);

        return sym;
    }
    else{
        int sym = 0;
        
        for(int i=0; i<8; i++){
            int b = br_get_bit(br);
            
            if(b == BIO_EOF){
                if(br_error(br)){
                    return HUF_EIO;
                }
                else{
                    return HUF_EINVAL;
                }
            }
            sym = (sym << 1) | b;
        }
        ahuf_split(t, sym);

        return sym;
    }
}

int ahuf_decompress(const char *src, const char *dst)
{
    if(!src || !dst || strcmp(src, dst) == 0){
        return HUF_EINVAL;
    }

    FILE *in = fopen(src, "rb");

    if(in == NULL){
        return HUF_EIO;
    }

    unsigned char hdr[16];

    if(fread(hdr, 1, sizeof(hdr), in) < (size_t)16){
        int err = ferror(in);
        fclose(in);
        if(err){
            return HUF_EIO;
        }
        else{
            return HUF_EINVAL;
        }
    }
    if(hdr[0] == 'H' && hdr[1] == 'F' && hdr[2] == 0x01 && hdr[3] == 0x02){
        (void)0;
    }
    else{
        fclose(in);
        return HUF_EINVAL;
    }
    
    unsigned long long orig_size = read_u64le(hdr + 4);     // 缺 crc 校验
    FILE *out = fopen(dst, "wb");

    if(out == NULL){
        fclose(in);
        return HUF_EIO;
    }

    ADTree t;
    BitReader br;

    ahuf_init(&t);
    br_init(&br, in);
    for(unsigned long long i=0; i<orig_size; i++){
        int sym = ahuf_get_symbol(&t, &br);
        if(sym < 0){
            fclose(out);
            fclose(in);
            remove(dst);
            return sym;
        }
        if(fputc(sym, out) == EOF){
            fclose(out);
            fclose(in);
            remove(dst);
            return HUF_EIO;
        }
    }

    int rc = HUF_OK;

    if(ferror(in) != 0){
        rc = HUF_EIO;
    }
    if(ferror(out) != 0){
        rc = HUF_EIO;
    }
    fclose(in);
    fclose(out);
    return rc;
}

static void write_u64le(unsigned char *p, unsigned long long v)
{
    for(int i=0; i<8; i++){
        p[i] = v & 0xFF;
        v >>= 8;
    }
}

int ahuf_compress(const char *src, const char *dst)
{
    if(!src || !dst || strcmp(src, dst) == 0){
        return HUF_EINVAL;
    }

    FILE *in = fopen(src, "rb");

    if(in == NULL){
        return HUF_EIO;
    }

    FILE *out = fopen(dst, "wb");

    if(out == NULL){
        fclose(in);
        return HUF_EIO;
    }

    unsigned char zero[16] = {0};

    if(fwrite(zero, 1, 16, out) != (size_t)16){
        fclose(out);
        fclose(in);
        remove(dst);
        return HUF_EIO;
    }
    
    ADTree t;
    BitWriter bw;
    unsigned char buf[8192];
    size_t got;
    unsigned long long total = 0;
    MD5Ctx md5;
    unsigned int crc = 0xFFFFFFFFu;
    unsigned char digest[16];
    
    ahuf_init(&t);
    md5_init(&md5);
    bw_init(&bw, out);
    while((got = fread(buf, 1, sizeof(buf), in)) > 0){
        for(size_t i=0; i<got; i++){
            ahuf_put_symbol(&t, buf[i], &bw);
        }
        total += (unsigned long long)got;
        md5_update(&md5, buf, got);
        crc = crc32_update(crc, buf, got);
    }
    if(ferror(in) != 0){
        fclose(out);
        fclose(in);
        remove(dst);
        return HUF_EIO;    
    }
    if(bw_finish(&bw) != BIO_OK){
        fclose(out);
        fclose(in);
        remove(dst);
        return HUF_EIO;
    }
    md5_final(&md5, digest);
    if(fwrite(digest, 1, 16, out) != 16){
        fclose(out);
        fclose(in);
        remove(dst);
        return HUF_EIO;
    }
    
    unsigned char hdr[16];
    int rc = HUF_OK;
    unsigned int c = ~crc;
    
    hdr[0] = 'H' ; hdr[1] = 'F';
    hdr[2] = 0x01 ; hdr[3] = 0x02;
    write_u64le(hdr + 4, total);
    hdr[12] = c & 0xFF;
    hdr[13] = (c >> 8) & 0xFF;
    hdr[14] = (c >> 16) & 0xFF;
    hdr[15] = c >> 24;
    if(fseek(out, 0, SEEK_SET) != 0){
        fclose(out);
        fclose(in);
        remove(dst);
        return HUF_EIO;
    }
    if(fwrite(hdr, 1, 16, out) != 16){
        fclose(out);
        fclose(in);
        remove(dst);
        return HUF_EIO;    
    }
    if(ferror(out) != 0){
        rc = HUF_EIO;
    }
    if(fclose(out) != 0){
        rc = HUF_EIO;
    }
    fclose(in);
    if(rc != HUF_OK){
        remove(dst);
    }
    return rc;
}