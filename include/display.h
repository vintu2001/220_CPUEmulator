#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include <stdio.h>
#include "cpu.h"
#include "memory.h"

/* ============================================================
   Text formatting for CPU state and RAM contents.

   RAM is printed two bytes (one 16-bit word) per row:

     Seg    Addr    Hex    Binary             ASCII  Word    Decimal  Meaning
    *Data   0x0004  0C 00  00001100 00000000  ..     0x000C       12  sum

   '*' at the start of a row means the row changed since the
   previous snapshot. Words are little endian: the low byte is at
   the lower address.
   ============================================================ */

/* Kind of each 16-bit word in the loaded program */
#define CODE_WORD_INSTR 0   /* first word of an instruction      */
#define CODE_WORD_EXT   1   /* extension word (address/constant) */

typedef struct {
    uint16_t addr;
    char     label[32];
} RamName;

typedef struct {
    const CPU     *cpu;        /* PC/SP markers and stack tags      */
    const Memory  *mem;        /* contents to print                 */
    const Memory  *prev;       /* earlier contents, or NULL         */
    uint32_t       code_size;  /* bytes loaded at 0x2000            */
    const uint8_t *code_kind;  /* CODE_WORD_* per word, or NULL     */
    const RamName *names;      /* labels for data words             */
    int            name_count;
    /* Optional, for the Program Layout view: registers R0..R3 recorded
       when CALL pushed each return address, stored as
       frame_args[word * 4 + register] (word indexed like
       cpu->stack_tags). Used to label stack frames "name(args)". */
    const uint16_t *frame_args;
    int             frame_arg_count;   /* how many of R0..R3 are arguments */
    const char     *call_name;
} RamView;

/* "name(3, 'A', 'C', 'B')": printable ASCII values are shown as
   characters, other values in decimal. */
void display_call_text(char *out, size_t size, const char *name,
                       const uint16_t *args, int count);

/* Classify each word of the loaded program by a linear sweep.
   `kinds` needs room for (size + 1) / 2 entries. */
void display_code_map(const Memory *mem, uint32_t size, uint8_t *kinds);

/* The loaded program: address, word, binary fields, instruction */
void display_load_listing(FILE *f, const Memory *mem, uint32_t size,
                          const uint8_t *kinds, const char *indent);

/* RAM rows for [base, base + len) */
void display_ram_header(FILE *f, const char *indent);
void display_ram_rows(FILE *f, const RamView *view, uint16_t base,
                      uint32_t len, const char *indent);

/* SPR, GPR and ALU panel. `prev` (may be NULL) marks changes. */
void display_cpu(FILE *f, const CPU *now, const CPU *prev, const char *indent);

/* One line (or a few) describing the clock tick that produced
   `after` from `before`. */
void display_tick(FILE *f, const CPU *before, const CPU *after);

/* "Z=0 N=0 C=0 V=0" */
void display_flags(char out[20], uint8_t flags);

const char *display_stack_tag(StackTag tag);

#endif /* DISPLAY_H */
