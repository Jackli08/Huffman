#include<stdio.h>
#include<string.h>
#include "cli.h"
#include "huffman.h"
#include "decode.h"
#include "adaptive.h"
#include "md5.h"
#include "container.h"

static void show_md5(const char *path)
{
    unsigned char d[16];
    int i;

    if(md5_file(path, d) != MD5_OK){
        fprintf(stderr, "md5: cannot read %s\n", path);
        return;
    }
    printf("md5: ");
    for(i = 0; i < 16; i++){
        printf("%02x", d[i]);
    }
    printf("\n");
}

static int md5_hex_val(int c)
{
    if(c >= '0' && c <= '9'){
        return c - '0';
    }
    else if(c >= 'a' && c <= 'f'){
        return c - 'a' + 10;
    }
    else if(c >= 'A' && c <= 'F'){
        return c - 'A' + 10;
    }
    else{
        return -1;
    }
}

static int parse_md5_hex(const char *s, unsigned char out[16])
{
    if(!s || strlen(s) != 32){
        return -1;
    }
    for(int i=0; i<16; i++){
        int hi = md5_hex_val(s[2 * i]);
        int lo = md5_hex_val(s[2 * i + 1]);

        if(hi < 0 || lo < 0){
            return -1;
        }
        out[i] = hi * 16 + lo;
    }
    return 0;
}

static int check_md5_pair(const char *a, const char *b)
{
    unsigned char d1[16], d2[16];

    if(md5_file(a, d1) == MD5_OK && md5_file(b, d2) == MD5_OK){
        if(memcmp(d1, d2, 16) == 0){
            printf("MD5 Match!\n");
            return 1;
        }
        else{
            fprintf(stderr, "MD5 Mismatch\n");
            return 0;
        }
    }
    else{
        fprintf(stderr, "MD5: Failed to read input file\n");
        return -1;
    }
}

int main(int argc, char **argv){
    int mode, rc, has_exp = 0;
    ArcCmd cmd;
    unsigned char exp_md5[16];
    const char *in = NULL, *out = NULL;
    
    if(argc >= 2 && strcmp(argv[1], "-v") == 0){
        if(argc != 4){
            cli_usage(argv[0]);
            return 1;
        }
        int r = check_md5_pair(argv[2], argv[3]);
        if(r == 1){
            return 0;
        }
        else if(r == -1){
            return 2;
        }
        else{
            return 3;
        }
    }
    if(argc == 5 && strcmp(argv[1], "-d") == 0){
        if(parse_md5_hex(argv[4], exp_md5) != 0){
            fprintf(stderr, "Invalid MD5 hex string (need 32 hex chars)\n");
            cli_usage(argv[0]);
            return 1;
        }
        in = argv[2];
        out = argv[3];
        mode = MODE_DECOMPRESS;
        has_exp = 1;
    }
    if(has_exp == 0){
        if(cli_parse(argc, argv, &mode, &in, &out) == 0){}
        else if(cli_parse_arc(argc, argv, &cmd) == 0){
            int arc_rc = ARC_OK;

            if(cmd.mode == MODE_PACK){
                arc_rc = arc_pack(cmd.archive, (const char *const *)cmd.srcs, (const char *const *)cmd.names, cmd.count);
            }
            else if(cmd.mode == MODE_PACK_TREE){
                arc_rc = arc_pack_tree(cmd.archive, cmd.path2, cmd.prefix);
            }
            else if(cmd.mode == MODE_EXTRACT){
                arc_rc = arc_extract(cmd.archive, cmd.path2);
            }
            else if(cmd.mode == MODE_LIST){
                arc_rc = arc_list(cmd.archive, stdout);
            }
            else{
                arc_rc = ARC_EINVAL;
            }
            cli_arc_free(&cmd);
            if(arc_rc == ARC_OK){
                return 0;
            }
            else{
                fprintf(stderr, "Archive failed (rc=%d)\n", arc_rc);
                if(arc_rc == ARC_EINVAL){
                    return 1;
                }
                else if(arc_rc == ARC_EIO){
                    return 2;
                }
                else{
                    return 3;
                }
            }
        }
        else{
            cli_usage(argv[0]);
            return 1;
        }
    }
    if(mode == MODE_COMPRESS){
        rc = huf_compress(in, out);
        if(rc != HUF_OK){
            fprintf(stderr, "compress failed (rc=%d)\n", rc);
            if(rc == HUF_EINVAL){
                return 1;
            }
            else{
                return 2;
            }
        }
        show_md5(in);
    }
    else if(mode == MODE_DECOMPRESS){
        rc = huf_decompress(in, out);
        if(rc == DEC_OK){
            if(has_exp != 0){
                unsigned char d[16];

                if(md5_file(out, d) != MD5_OK){
                   fprintf(stderr, "MD5: Failed to read output file\n");
                   return 2;
                }
                else{
                    if(memcmp(d, exp_md5, 16) == 0){
                        printf("MD5 Match!\n");
                        return 0;
                    }
                    else{
                        fprintf(stderr, "MD5 Mismatch\n");
                        return 3;
                    }
                }
            }
            else{
                show_md5(out);
                return 0;
            }
        }
        else{
            fprintf(stderr, "decompress failed (rc=%d)\n", rc);
            if(rc == DEC_EINVAL){
                return 1;
            }
            else if(rc == DEC_EIO){
                return 2;
            }
            else{
                return 3;
            }
        }
    }
    else if(mode == MODE_ADAPTIVE){
        rc = ahuf_compress(in, out);
        if(rc == HUF_OK){
            show_md5(in);
            return 0;
        }
        else{
            fprintf(stderr, "compress failed (rc=%d)\n", rc);
            if(rc == HUF_EINVAL){
                return 1;
            }
            else{
                return 2;
            }
        }

    }
    else{
        cli_usage(argv[0]);
        return 1;
    }

    return 0;
}
