#ifndef ISA_TABLE_H
#define ISA_TABLE_H

#include <stddef.h>
#include <stdint.h>
#include "isa.h"

/* ============================================================
   One row per instruction. The assembler, the CPU decoder, the
   disassembler, and `emu16 isa` all read this table, so the ISA
   is defined in exactly one place.
   ============================================================ */

/* Operand syntax accepted by the assembler */
typedef enum {
    FMT_NONE,       /* HALT                                 */
    FMT_REG,        /* PUSH Rd                              */
    FMT_REG_SRC,    /* ADD Rd, Rs | #imm | [addr] | [Rs]    */
    FMT_TARGET,     /* JMP label | address                  */
    FMT_REG_PORT,   /* OUT Rd, [port]                       */
    FMT_REG_IMM16   /* MOVW Rd, #imm16 | label              */
} OperandFormat;

/* Bit masks for allowed addressing modes */
#define MODES_REG   (1u << MODE_REG)
#define MODES_IMM   (1u << MODE_IMM)
#define MODES_DIR   (1u << MODE_DIRECT)
#define MODES_IND   (1u << MODE_INDIRECT)
#define MODES_ALL   (MODES_REG | MODES_IMM | MODES_DIR | MODES_IND)

typedef struct {
    const char   *mnemonic;
    Opcode        opcode;
    OperandFormat format;
    uint8_t       modes;        /* allowed MODE values (bit mask)    */
    const char   *syntax;       /* assembly syntax                   */
    const char   *operation;    /* register-transfer description     */
    const char   *flags;        /* FLAGS this instruction changes:
                                   "Z N C V", "Z N C, V=0" (V cleared),
                                   "Z N, C=V=0", or "unchanged"      */
    const char   *group;        /* category for the printed table    */
    /* Example encoding shown by `emu16 isa` */
    uint8_t       ex_mode, ex_dst, ex_src;
    uint16_t      ex_ext;
} IsaEntry;

/* Entry for an opcode, or NULL if the opcode is undefined */
const IsaEntry *isa_lookup(uint8_t opcode);

/* Entry for a mnemonic (case-insensitive), or NULL */
const IsaEntry *isa_find(const char *mnemonic);

/* Number of entries and indexed access, in opcode order */
int             isa_count(void);
const IsaEntry *isa_entry(int index);

/* Name of an addressing mode: "REG", "IMM", "DIRECT", "INDIRECT" */
const char *isa_mode_name(uint8_t mode);

/* 1 if this instruction word is followed by an extension word */
int isa_has_extension(uint16_t word);

/* 1 if the opcode is defined and the mode is allowed for it */
int isa_is_valid(uint16_t word);

/* Write an instruction word as "oooooo mm dd ssssss" (19 chars + NUL) */
void isa_format_fields(uint16_t word, char out[20]);

/* Write a 16-bit value as "bbbbbbbb bbbbbbbb" (17 chars + NUL) */
void isa_format_bits16(uint16_t value, char out[18]);

/* Write an 8-bit value as "bbbbbbbb" (8 chars + NUL) */
void isa_format_bits8(uint8_t value, char out[9]);

/* Disassemble one instruction into text such as "MOV R0, #5".
   `ext` is used only when the word has an extension word.
   Returns the instruction size in bytes (2 or 4). An undefined
   opcode or disallowed mode produces "??? (invalid)" and size 2. */
int isa_disassemble(uint16_t word, uint16_t ext, char *out, size_t out_size);

#endif /* ISA_TABLE_H */
