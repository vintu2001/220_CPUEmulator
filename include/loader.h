#ifndef LOADER_H
#define LOADER_H

#include <stddef.h>
#include <stdint.h>

/* ============================================================
   Program loader.

   Two input formats:
     *.bin  raw little-endian machine code from sim16asm
     *.mc   hand-written machine code, one 16-bit word per line,
            written either as 16 binary digits (spaces and '_'
            allowed between fields) or as exactly 4 hex digits
            (optional 0x prefix). ';' starts a comment.

            000010 01 00 000101   ; MOV R0, #5
            0x0905                ; same word in hex

   Both produce the bytes that get copied to RAM at 0x2000.
   ============================================================ */

/* Parse .mc text. Returns 0, or -1 with a message in `err`. */
int loader_parse_mc(const char *text, uint8_t *out, uint32_t capacity,
                    uint32_t *out_size, char *err, size_t err_size);

/* Load a .bin or .mc file. Returns 0, or -1 with a message in `err`. */
int loader_load_file(const char *path, uint8_t *out, uint32_t capacity,
                     uint32_t *out_size, char *err, size_t err_size);

#endif /* LOADER_H */
