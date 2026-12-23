#include<stdio.h>
#include "cli.h"
#include "huffman.h"
#include "decode.h"
#include "adaptive.h"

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
    }
    else if(mode == MODE_DECOMRESS){
        rc = huf_decompress(in, out);
        if(rc == DEC_OK){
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
    else{
        cli_usage(argv[0]);
        return 1;
    }

    return 0;
}
