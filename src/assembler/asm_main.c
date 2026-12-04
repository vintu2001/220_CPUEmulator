#include <stdio.h>
#include <string.h>
#include "assembler.h"

/* sim16asm: command-line front end for the assembler */
int main(int argc, char *argv[]) {
    int listing = 0, arg = 1;
    if (arg < argc && strcmp(argv[arg], "-l") == 0) { listing = 1; arg++; }

    if (argc - arg != 2) {
        fprintf(stderr,
                "Usage: %s [-l] <source.asm> <output.bin>\n"
                "  -l   also print a listing: address, word, binary fields, source\n",
                argv[0]);
        return 2;
    }
    return assemble_file(argv[arg], argv[arg + 1], listing) == 0 ? 0 : 1;
}
