#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "assembler.h"

/* ============================================================
   Two-pass encoder. The ISA table (isa_table.c) decides which
   operands each instruction accepts, so the assembler and the
   CPU decoder always agree.
   ============================================================ */

AsmContext *asm_new(const char *source_name) {
    AsmContext *ctx = malloc(sizeof(*ctx));
    if (!ctx) return NULL;
    asm_init(ctx);
    ctx->source_name = source_name;
    return ctx;
}

void asm_free(AsmContext *ctx) { free(ctx); }

void asm_init(AsmContext *ctx) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->current_addr = CODE_SEG_BASE;
}

static void emit_byte(AsmContext *ctx, uint8_t value) {
    if (ctx->output_size >= CODE_SEG_SIZE) {
        asm_error(ctx, 0, "program is larger than the %u-byte Code segment", CODE_SEG_SIZE);
        return;
    }
    ctx->output[ctx->output_size++] = value;
}

static void emit_word(AsmContext *ctx, uint16_t word) {
    emit_byte(ctx, (uint8_t)(word & 0xFF));   /* little endian */
    emit_byte(ctx, (uint8_t)(word >> 8));
}

static int string_size(const ParsedLine *pl) {
    int n = pl->string_len + 1;               /* text + NUL */
    return n + (n & 1);                       /* pad to a word boundary */
}

static int operand_count(const IsaEntry *e) {
    switch (e->format) {
        case FMT_NONE:                 return 0;
        case FMT_REG: case FMT_TARGET: return 1;
        default:                       return 2;
    }
}

/* Bytes the line will occupy; must match what encode() emits. */
static int line_size(const ParsedLine *pl) {
    if (pl->is_string_directive) return string_size(pl);
    if (pl->token_count == 0) return 0;
    const IsaEntry *e = isa_find(pl->tokens[0].text);
    if (!e) return 0;
    switch (e->format) {
        case FMT_TARGET: case FMT_REG_PORT: case FMT_REG_IMM16:
            return 4;
        case FMT_REG_SRC:
            return (pl->token_count > 2 && pl->tokens[2].type == TOK_ADDR_DIRECT) ? 4 : 2;
        default:
            return 2;
    }
}

static void describe_modes(uint8_t modes, char *out, size_t size) {
    static const char *names[4] = { "register", "#immediate", "[address]", "[register]" };
    out[0] = '\0';
    for (int m = 0; m < 4; m++) {
        if (!(modes & (1u << m))) continue;
        if (out[0]) strncat(out, " or ", size - strlen(out) - 1);
        strncat(out, names[m], size - strlen(out) - 1);
    }
}

/* ------------------------------------------------------------
   encode: append the machine code for one instruction line
   ------------------------------------------------------------ */
static int encode(AsmContext *ctx, const ParsedLine *pl) {
    const Token *t = pl->tokens;
    const IsaEntry *e = isa_find(t[0].text);
    int line = pl->line_num;

    if (!e) { asm_error(ctx, line, "unknown instruction '%s'", t[0].text); return -1; }

    int want = operand_count(e);
    if (pl->token_count - 1 != want) {
        asm_error(ctx, line, "%s takes %d operand(s), found %d (syntax: %s)",
                  e->mnemonic, want, pl->token_count - 1, e->syntax);
        return -1;
    }
    if (want >= 1 && e->format != FMT_TARGET && t[1].type != TOK_REGISTER) {
        asm_error(ctx, line, "%s: first operand must be R0-R3 (syntax: %s)",
                  e->mnemonic, e->syntax);
        return -1;
    }

    uint8_t  rd = want >= 1 ? t[1].reg_val : 0;
    uint16_t ext = 0;
    int found;

    switch (e->format) {
        case FMT_NONE:
            emit_word(ctx, MAKE_INSTR(e->opcode, MODE_REG, 0, 0));
            return 0;

        case FMT_REG:
            emit_word(ctx, MAKE_INSTR(e->opcode, MODE_REG, rd, 0));
            return 0;

        case FMT_TARGET:
            if (t[1].type == TOK_LABEL_REF) {
                ext = sym_resolve(&ctx->symbols, t[1].text, &found);
                if (!found) { asm_error(ctx, line, "undefined label '%s'", t[1].text); return -1; }
            } else if (t[1].type == TOK_NUMBER || t[1].type == TOK_ADDR_DIRECT) {
                ext = t[1].addr_val;
            } else {
                asm_error(ctx, line, "%s needs a label or an address", e->mnemonic);
                return -1;
            }
            emit_word(ctx, MAKE_INSTR(e->opcode, MODE_DIRECT, 0, 0));
            emit_word(ctx, ext);
            return 0;

        case FMT_REG_PORT:
            if (t[2].type == TOK_ADDR_DIRECT || t[2].type == TOK_NUMBER) ext = t[2].addr_val;
            else if (t[2].type == TOK_IMMEDIATE) ext = (uint16_t)t[2].int_val;
            else { asm_error(ctx, line, "%s needs a port address such as [0xF002]", e->mnemonic); return -1; }
            if (ext < MMIO_BASE || ext > MMIO_END) {
                asm_error(ctx, line, "port 0x%04X is outside the MMIO window 0xF000-0xF0FF", ext);
                return -1;
            }
            emit_word(ctx, MAKE_INSTR(e->opcode, MODE_DIRECT, rd, 0));
            emit_word(ctx, ext);
            return 0;

        case FMT_REG_IMM16:
            if (t[2].type == TOK_IMMEDIATE) {
                ext = (uint16_t)t[2].int_val;
            } else if (t[2].type == TOK_LABEL_REF) {
                ext = sym_resolve(&ctx->symbols, t[2].text, &found);
                if (!found) { asm_error(ctx, line, "undefined label '%s'", t[2].text); return -1; }
            } else {
                asm_error(ctx, line, "MOVW needs #imm16 or a label");
                return -1;
            }
            emit_word(ctx, MAKE_INSTR(e->opcode, MODE_DIRECT, rd, 0));
            emit_word(ctx, ext);
            return 0;

        case FMT_REG_SRC: {
            const Token *src = &t[2];
            uint8_t mode, field = 0;
            switch (src->type) {
                case TOK_REGISTER:    mode = MODE_REG;      field = src->reg_val; break;
                case TOK_IMMEDIATE:   mode = MODE_IMM;      break;
                case TOK_ADDR_DIRECT: mode = MODE_DIRECT;   ext = src->addr_val;  break;
                case TOK_ADDR_INDIR:  mode = MODE_INDIRECT; field = src->reg_val; break;
                default:
                    asm_error(ctx, line, "%s: invalid operand '%s'", e->mnemonic, src->text);
                    return -1;
            }
            if (!(e->modes & (1u << mode))) {
                char allowed[80];
                describe_modes(e->modes, allowed, sizeof(allowed));
                asm_error(ctx, line, "%s: second operand must be %s (syntax: %s)",
                          e->mnemonic, allowed, e->syntax);
                return -1;
            }
            if (mode == MODE_IMM) {
                int32_t v = src->int_val;
                int shift = e->opcode == OP_SHL || e->opcode == OP_SHR;
                if (shift && (v < 0 || v > MAX_SHIFT)) {
                    asm_error(ctx, line, "%s: shift amount %d is outside 0..%d",
                              e->mnemonic, v, MAX_SHIFT);
                    return -1;
                }
                if (v < -32 || v > 31) {
                    asm_error(ctx, line, "immediate %d is outside -32..31%s", v,
                              e->opcode == OP_MOV ? "; use MOVW for 16-bit values" : "");
                    return -1;
                }
                field = (uint8_t)(v & 0x3F);
            }
            emit_word(ctx, MAKE_INSTR(e->opcode, mode, rd, field));
            if (mode == MODE_DIRECT) emit_word(ctx, ext);
            return 0;
        }
    }
    return -1;
}

/* ------------------------------------------------------------
   Pass 1: addresses and labels
   ------------------------------------------------------------ */
int asm_pass1(AsmContext *ctx) {
    ctx->current_addr  = CODE_SEG_BASE;
    ctx->symbols.count = 0;

    for (int i = 0; i < ctx->line_count; i++) {
        ParsedLine *pl = &ctx->lines[i];
        pl->addr = ctx->current_addr;

        if (pl->token_count > 0 && pl->tokens[0].type != TOK_MNEMONIC)
            asm_error(ctx, pl->line_num, "unknown instruction '%s'", pl->tokens[0].text);

        if (pl->has_label && sym_add(&ctx->symbols, pl->label, ctx->current_addr) != 0)
            asm_error(ctx, pl->line_num, "label '%s' is defined twice (or too many labels)",
                      pl->label);

        ctx->current_addr = (uint16_t)(ctx->current_addr + line_size(pl));
    }
    return ctx->errors ? -1 : 0;
}

/* ------------------------------------------------------------
   Pass 2: machine code
   ------------------------------------------------------------ */
int asm_pass2(AsmContext *ctx) {
    ctx->output_size = 0;

    for (int i = 0; i < ctx->line_count; i++) {
        ParsedLine *pl = &ctx->lines[i];
        pl->out_offset = ctx->output_size;

        if (pl->is_string_directive) {
            for (int j = 0; j < pl->string_len; j++)
                emit_byte(ctx, (uint8_t)pl->string_data[j]);
            emit_byte(ctx, 0);
            if ((pl->string_len + 1) & 1) emit_byte(ctx, 0);
        } else if (pl->token_count > 0) {
            encode(ctx, pl);
        }
        pl->out_size = ctx->output_size - pl->out_offset;
    }
    return ctx->errors ? -1 : 0;
}

int asm_assemble(AsmContext *ctx) {
    if (asm_pass1(ctx) != 0) return -1;
    return asm_pass2(ctx);
}

int asm_write_bin(const AsmContext *ctx, const char *out_path) {
    FILE *f = fopen(out_path, "wb");
    if (!f) {
        fprintf(stderr, "error: cannot write '%s'\n", out_path);
        return -1;
    }
    size_t written = fwrite(ctx->output, 1, ctx->output_size, f);
    int failed = fclose(f) != 0 || written != ctx->output_size;
    if (failed) fprintf(stderr, "error: failed writing '%s'\n", out_path);
    return failed ? -1 : 0;
}

void asm_print_listing(const AsmContext *ctx, FILE *out) {
    fprintf(out, "Addr    Word  Binary (opcode mode dst src)  Source\n");
    fprintf(out, "------  ----  ----------------------------  ------\n");
    for (int i = 0; i < ctx->line_count; i++) {
        const ParsedLine *pl = &ctx->lines[i];
        if (pl->out_size == 0) {
            fprintf(out, "%-44s  %s\n", "", pl->raw_text);
            continue;
        }
        for (uint32_t off = 0; off < pl->out_size; off += 2) {
            uint32_t at = pl->out_offset + off;
            uint16_t w = (uint16_t)(ctx->output[at] |
                         (at + 1 < ctx->output_size ? ctx->output[at + 1] << 8 : 0));
            char bits[20];
            if (off == 0 && !pl->is_string_directive) isa_format_fields(w, bits);
            else isa_format_bits16(w, bits);
            fprintf(out, "0x%04X  %04X  %-28s  %s\n", CODE_SEG_BASE + at, w, bits,
                    off == 0 ? pl->raw_text
                             : (pl->is_string_directive ? "" : "  (extension word)"));
        }
    }
}

int assemble_file(const char *source_path, const char *out_path, int listing) {
    AsmContext *ctx = asm_new(source_path);
    if (!ctx) { fprintf(stderr, "error: out of memory\n"); return -1; }

    int rc = -1;
    if (lex_file(ctx, source_path) >= 0 && asm_assemble(ctx) == 0 &&
        asm_write_bin(ctx, out_path) == 0) {
        if (listing) asm_print_listing(ctx, stdout);
        printf("emu16asm: %s -> %s (%u bytes, %d label%s)\n",
               source_path, out_path, ctx->output_size, ctx->symbols.count,
               ctx->symbols.count == 1 ? "" : "s");
        rc = 0;
    } else if (ctx->errors) {
        fprintf(stderr, "emu16asm: %d error(s); no output written\n", ctx->errors);
    }
    asm_free(ctx);
    return rc;
}
