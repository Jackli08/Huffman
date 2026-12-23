#include<stdio.h>
#include "cli.h"
#include "huffman.h"
#include "decode.h"
#include "adaptive.h"
#include "md5.h"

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

int main(int argc, char **argv){
    int mode, rc;
    const char *in = NULL, *out = NULL;
    
    if(cli_parse(argc, argv, &mode, &in, &out) != 0){
        cli_usage(argv[0]);
        return 1;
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
            show_md5(out);
            return 0;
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
