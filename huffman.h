/* huffman.h —— 哈夫曼树与码表（只读调用，不改）
 *
 * 节点布局
 *   nodes[0..255]    叶子：nodes[s] 对应符号 s；left = right = -1；min_sym = s
 *   nodes[256..n-1]  内部节点：按创建顺序递增；left/right 存子节点在 nodes[] 的下标
 *   n                已用节点总数 = 256 + 内部节点数
 *   root             树根下标（仅 huf_build 成功后有效）
 *                    单符号时 root 是该符号的叶子下标，不是 n-1
 *
 * 同频定序（两端重建同一棵树的关键）
 *   比较规则为严格全序：freq 小者优先；freq 相等时 min_sym 小者优先。
 *   min_sym = 子树内最小符号序号（叶子即自身，内部节点取两个孩子较小者）。
 *   规则只由频率表决定，与堆的实现、合并的执行顺序无关。
 *
 * 码表位序（MSB-first，与 bitio 写入方向一致）
 *   code[sym] 的第 i 位（i 从 0 计，即最先写出的位）存放在
 *   code[sym][i >> 3] 的 (7 - (i & 7)) 位。
 *   freq 为 0 的符号不入树，code_len 保持 0。
 *   单符号退化：code_len = 1，该位为 0。
 *
 * 前置约定
 *   huf_gen_codes 必须在 huf_build 成功之后调用。
 * 
 * 文件格式（多字节整数一律小端）
 *   16 字节定长头
 *     magic      2B   'H','F'（0x48 0x46）
 *     version    1B   0x01
 *     flags      1B   bit0=1 表示 STORED，= 0 表示静态，= 2 表示自适应
 *     orig_size  8B   原始长度
 *     crc32      4B   原始数据的 CRC-32（IEEE，0xEDB88320）
 *   flags.bit0=0（压缩）：头后依次为
 *     N          2B   频率非零的符号数（1..256）
 *     N 个表项        每项 1B sym + varint(freq)，按 sym 升序
 *     位流            各符号码字按 MSB-first 首尾相接，末字节不足补 0
 *   flags.bit0=1（STORED）：头后直接是 orig_size 字节原始数据，无 N 无表项
 *
 *   varint：每字节低 7 位装数据（低位组在前），最高位=1 表示还有后续字节
 * 
 *   文件末尾追加 16B 源文件 MD5 摘要
 *
 *   huf_compress 行为：全零频率或压缩版总大小 >= STORED 版时写 STORED；
 *   成功返回 HUF_OK；文件/内存失败返回 HUF_EIO。
 * 
 */

#ifndef HUFFMAN_H
#define HUFFMAN_H

#define SYM_CNT 256

#define HUF_OK 0
#define HUF_EINVAL (-1)   /* 参数无效：空指针 */
#define HUF_ENOSYM (-2)   /* 全零频率：无可编码符号，调用方走 STORED */
#define HUF_EIO (-3)   /* 文件打开/读写失败，或内存分配失败（huf_compress 用） */

typedef struct{
    unsigned long long freq;
    int left;
    int right;
    int min_sym;
}HNode;

typedef struct{
    HNode nodes[2 * SYM_CNT];
    int   n;
    int   root;
    unsigned char code[SYM_CNT][32];
    int   code_len[SYM_CNT];
}HufTree;

int huf_build(const unsigned long long freq[SYM_CNT], HufTree *t);
int huf_gen_codes(HufTree *t);
int huf_compress(const char *src, const char *dst);

#endif
