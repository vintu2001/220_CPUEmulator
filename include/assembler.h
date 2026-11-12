#ifndef ASSEMBLER_H
#define ASSEMBLER_H

#include <stdint.h>
#include <stdio.h>
#include "isa.h"
#include "isa_table.h"

/* ============================================================
   Emu16 two-pass assembler: .asm source -> .bin machine code.

   Pass 1  walk the lines, give each one an address, and record
           every label -> address in the symbol table.
   Pass 2  encode each instruction with MAKE_INSTR and append the
           extension word when the mode is DIRECT.

   Syntax
     label:                ; define a label
     MNEMONIC              ; NOP, HALT, RET
     MNEMONIC Rd           ; PUSH R0, INC R1
     MNEMONIC Rd, Rs       ; ADD R0, R1          (mode REG)
     MNEMONIC Rd, #imm     ; MOV R0, #5          (mode IMM, -32..31)
     MNEMONIC Rd, [addr]   ; LOAD R0, [0x0004]   (mode DIRECT)
     MNEMONIC Rd, [Rs]     ; STORE R0, [R3]      (mode INDIRECT)
     MNEMONIC label        ; JMP loop, CALL f    (mode DIRECT)
     MOVW Rd, #imm16       ; 16-bit constant     (mode DIRECT)
     name: .string "text"  ; bytes + NUL, padded to an even size
     ; comment             ; ';' outside quotes starts a comment
   Mnemonics, registers, and labels are case-insensitive.
   ============================================================ */

#define MAX_LABELS       256
#define MAX_LABEL_LEN    64
#define MAX_LINE_LEN     256
#define MAX_TOKENS       8
#define MAX_TOKEN_LEN    64
#define MAX_LINES        4096

typedef enum {
    TOK_MNEMONIC,     /* MOV, ADD, JMP ...                 */
    TOK_REGISTER,     /* R0..R3                            */
    TOK_IMMEDIATE,    /* #5, #-3, #0x1F, #0b101            */
    TOK_NUMBER,       /* bare number: 0x2008 (jump target) */
    TOK_LABEL_REF,    /* identifier used as an operand     */
    TOK_ADDR_DIRECT,  /* [0x0010]                          */
    TOK_ADDR_INDIR,   /* [R1]                              */
    TOK_UNKNOWN
} TokenType;

typedef struct {
    TokenType type;
    char      text[MAX_TOKEN_LEN];
    int32_t   int_val;    /* value of an immediate or number    */
    uint8_t   reg_val;    /* register number                    */
    uint16_t  addr_val;   /* address of [addr] or a bare number */
} Token;

typedef struct {
    char     name[MAX_LABEL_LEN];
    uint16_t address;
} Symbol;

typedef struct {
    Symbol entries[MAX_LABELS];
    int    count;
} SymbolTable;

typedef struct {
    int      line_num;                 /* 1-based source line         */
    Token    tokens[MAX_TOKENS];
    int      token_count;
    int      has_label;
    char     label[MAX_LABEL_LEN];
    int      is_string_directive;
    char     string_data[MAX_LINE_LEN];
    int      string_len;               /* bytes in string_data        */
    uint16_t addr;                     /* address from pass 1         */
    uint32_t out_offset;               /* first output byte (pass 2)  */
    uint32_t out_size;                 /* bytes emitted (pass 2)      */
    char     raw_text[MAX_LINE_LEN];   /* source text for listings    */
} ParsedLine;

/* The context is several MB; allocate it with asm_new(). */
typedef struct {
    const char *source_name;           /* used in error messages      */
    FILE       *error_stream;          /* where errors go; NULL = stderr */
    ParsedLine  lines[MAX_LINES];
    int         line_count;
    SymbolTable symbols;
    uint8_t     output[CODE_SEG_SIZE];
    uint32_t    output_size;
    uint16_t    current_addr;
    int         errors;
} AsmContext;

/* Errors returned by lex_line */
#define LEX_ERR_LABEL        (-1)   /* label is not an identifier       */
#define LEX_ERR_UNTERMINATED (-2)   /* quote opened but never closed    */
#define LEX_ERR_STRING       (-3)   /* .string needs exactly one "..."  */
#define LEX_ERR_DIRECTIVE    (-4)   /* unknown directive                */
#define LEX_ERR_TOKENS       (-5)   /* too many operands                */

/* ── Lifecycle ─────────────────────────────────────────────── */
AsmContext *asm_new(const char *source_name);
void        asm_free(AsmContext *ctx);
void        asm_init(AsmContext *ctx);

/* ── Lexer ─────────────────────────────────────────────────── */
int  lex_line(const char *line, int line_num, ParsedLine *out);
int  lex_source(AsmContext *ctx, const char *text);   /* -1 on error */
int  lex_file(AsmContext *ctx, const char *path);     /* -1 on error */
const char *lex_error_message(int code);

/* ── Passes ────────────────────────────────────────────────── */
int  asm_pass1(AsmContext *ctx);
int  asm_pass2(AsmContext *ctx);
int  asm_assemble(AsmContext *ctx);                   /* both passes */

/* ── Output ────────────────────────────────────────────────── */
int  asm_write_bin(const AsmContext *ctx, const char *out_path);
void asm_print_listing(const AsmContext *ctx, FILE *out);

/* Assemble a file to a .bin; prints a listing when `listing` != 0 */
int  assemble_file(const char *source_path, const char *out_path, int listing);

/* ── Helpers ───────────────────────────────────────────────── */
int      sym_add(SymbolTable *st, const char *name, uint16_t address);
int      sym_find(const SymbolTable *st, const char *name);
uint16_t sym_resolve(const SymbolTable *st, const char *name, int *found);

int  parse_register(const char *text, uint8_t *out_reg);
int  parse_immediate(const char *text, int32_t *out_val);
int  parse_mnemonic(const char *text, Opcode *out_op, int *out_operands);
void asm_error(AsmContext *ctx, int line_num, const char *fmt, ...);

#endif /* ASSEMBLER_H */
