/* Unit tests for the lexer, the encoder, and the shared ISA table. */
#include <string.h>
#include "assembler.h"
#include "check.h"

static AsmContext *ctx;
static FILE       *errors;          /* error messages are captured here */
static char        last_error[512];

/* Assemble `source`; returns 0 on success. The error text (if any)
   is left in last_error. */
static int assemble(const char *source) {
    asm_init(ctx);
    ctx->source_name  = "test";
    ctx->error_stream = errors;
    rewind(errors);
    int rc = lex_source(ctx, source) < 0 ? -1 : asm_assemble(ctx);
    fputc('\0', errors);
    rewind(errors);
    size_t n = fread(last_error, 1, sizeof(last_error) - 1, errors);
    last_error[n] = '\0';
    rewind(errors);
    return rc;
}

static int error_says(const char *needle) { return strstr(last_error, needle) != NULL; }

static uint16_t out_word(int index) {
    return (uint16_t)(ctx->output[2 * index] | ctx->output[2 * index + 1] << 8);
}

static void test_parsers(void) {
    uint8_t r;
    int32_t v;
    CHECK(parse_register("R0", &r) && r == 0 && parse_register("r3", &r) && r == 3,
          "registers R0..R3, case-insensitive");
    CHECK(!parse_register("R4", &r) && !parse_register("R", &r) && !parse_register(NULL, &r),
          "invalid registers rejected");
    CHECK(parse_immediate("#5", &v) && v == 5, "#5");
    CHECK(parse_immediate("#-32", &v) && v == -32, "#-32");
    CHECK(parse_immediate("#0x1F", &v) && v == 31, "#0x1F");
    CHECK(parse_immediate("#0b1010", &v) && v == 10, "#0b1010");
    CHECK(!parse_immediate("#", &v) && !parse_immediate("#0b", &v) &&
          !parse_immediate("#xyz", &v) && !parse_immediate("#65536", &v) &&
          !parse_immediate("5", &v), "malformed immediates rejected");

    Opcode op;
    int n;
    CHECK(parse_mnemonic("mov", &op, &n) && op == OP_MOV && n == 2, "MOV: 2 operands");
    CHECK(parse_mnemonic("CALL", &op, &n) && op == OP_CALL && n == 1, "CALL: 1 operand");
    CHECK(parse_mnemonic("RET", &op, &n) && op == OP_RET && n == 0, "RET: 0 operands");
    CHECK(!parse_mnemonic("TYPO", &op, &n), "unknown mnemonic rejected");
}

static void test_lexer(void) {
    ParsedLine pl;
    CHECK(lex_line("  MOV R0, #5  ; comment", 1, &pl) == 3 &&
          pl.tokens[0].type == TOK_MNEMONIC && pl.tokens[1].type == TOK_REGISTER &&
          pl.tokens[2].type == TOK_IMMEDIATE && pl.tokens[2].int_val == 5, "MOV R0, #5");
    CHECK(lex_line("; only a comment", 2, &pl) == 0, "comment line has no tokens");
    CHECK(lex_line("loop:", 3, &pl) == 0 && pl.has_label && strcmp(pl.label, "LOOP") == 0,
          "label alone");
    CHECK(lex_line("done: HALT", 4, &pl) == 1 && pl.has_label, "label + instruction");
    CHECK(lex_line("LOAD R1, [0x0010]", 5, &pl) == 3 && pl.tokens[2].type == TOK_ADDR_DIRECT &&
          pl.tokens[2].addr_val == 0x10, "direct address");
    CHECK(lex_line("LOAD R1, [ R2 ]", 6, &pl) == 3 && pl.tokens[2].type == TOK_ADDR_INDIR &&
          pl.tokens[2].reg_val == 2, "indirect register");
    CHECK(lex_line("JMP 0x2008", 7, &pl) == 2 && pl.tokens[1].type == TOK_NUMBER &&
          pl.tokens[1].addr_val == 0x2008, "bare number");
    CHECK(lex_line("9bad: HALT", 8, &pl) == LEX_ERR_LABEL, "label starting with a digit rejected");
    CHECK(lex_line(".word 5", 9, &pl) == LEX_ERR_DIRECTIVE, "unknown directive rejected");

    CHECK(lex_line("msg: .string \"Hi\\n\"", 10, &pl) == 0 && pl.is_string_directive &&
          strcmp(pl.string_data, "Hi\n") == 0 && pl.string_len == 3, ".string with escape");
    CHECK(lex_line(".string \"a;b\" ; real comment", 11, &pl) == 0 &&
          strcmp(pl.string_data, "a;b") == 0, "regression: ';' inside quotes is kept");
    CHECK(lex_line(".string \"abc", 12, &pl) == LEX_ERR_UNTERMINATED,
          "regression: unterminated .string rejected");
    CHECK(lex_line(".string \"a\" junk", 13, &pl) == LEX_ERR_STRING, "text after .string rejected");
    CHECK(lex_line(".string abc", 14, &pl) == LEX_ERR_STRING, ".string without quotes rejected");
}

static void test_encoding(void) {
    CHECK(assemble("MOV R0, #5\nHALT\n") == 0 && ctx->output_size == 4 &&
          out_word(0) == 0x0905 && out_word(1) == 0x0400, "MOV R0,#5 = 0x0905; HALT = 0x0400");
    CHECK(ctx->output[0] == 0x05 && ctx->output[1] == 0x09, "output is little endian");

    CHECK(assemble("STORE R0, [0x0004]\n") == 0 && out_word(0) == 0x1200 && out_word(1) == 0x0004,
          "STORE direct = 0x1200 + extension word");
    CHECK(assemble("ADD R0, R1\nMUL R0, R1\nPOP R1\nRET\n") == 0 &&
          out_word(0) == 0x1C01 && out_word(1) == 0x2401 && out_word(2) == 0x1840 &&
          out_word(3) == 0x6800, "ADD, MUL, POP, RET encodings");
    CHECK(assemble("MOV R0, #-1\n") == 0 && out_word(0) == 0x093F, "negative immediate is 6-bit two's complement");

    CHECK(assemble("start: MOV R0, #0\nloop: INC R0\nCMP R0, #3\nJNZ loop\nJMP end\nend: HALT\n") == 0,
          "labels assemble");
    CHECK(ctx->symbols.count == 3 && sym_resolve(&ctx->symbols, "LOOP", NULL) == 0x2002 &&
          sym_resolve(&ctx->symbols, "END", NULL) == 0x200E, "label addresses");
    CHECK(out_word(4) == 0x2002 && out_word(6) == 0x200E, "backward and forward references resolve");

    CHECK(assemble("JMP 0x2008\n") == 0 && out_word(1) == 0x2008, "numeric jump target");
    CHECK(assemble("MOVW R3, #0x1234\n") == 0 && out_word(0) == 0x7AC0 && out_word(1) == 0x1234,
          "MOVW 16-bit constant");
    CHECK(assemble("OUT R0, [0xF002]\n") == 0 && out_word(1) == 0xF002, "OUT port");

    CHECK(assemble("JMP s\nm: .string \"a;b\"\ns: HALT\n") == 0 && ctx->output_size == 10 &&
          memcmp(ctx->output + 4, "a;b\0", 4) == 0 && sym_resolve(&ctx->symbols, "S", NULL) == 0x2008,
          "regression: .string bytes with ';' survive assembly");
    CHECK(assemble("m: .string \"abc\"\nHALT\n") == 0 && ctx->output_size == 6,
          ".string padded to an even size (abc + NUL)");
}

static void test_errors(void) {
    CHECK(assemble("MOV R0, #1\nTYPO R1\nHALT\n") != 0 &&
          error_says("test:2: error: unknown instruction 'TYPO'"), "unknown instruction, with line number");
    CHECK(assemble("JMP nowhere\n") != 0 && error_says("undefined label 'NOWHERE'"),
          "undefined label rejected");
    CHECK(assemble("a: NOP\na: NOP\n") != 0 && error_says("defined twice"), "duplicate label rejected");
    CHECK(assemble("MOV R0, #32\n") != 0 && error_says("use MOVW"), "immediate above 31 rejected");
    CHECK(assemble("MOV R0, #-33\n") != 0, "immediate below -32 rejected");
    CHECK(assemble("SHL R0, R1\n") != 0 && error_says("must be #immediate"),
          "regression: SHL with a register amount rejected");
    CHECK(assemble("SHL R0, #16\n") != 0 && error_says("outside 0..15"), "shift amount above 15 rejected");
    CHECK(assemble("SHL R0, #15\n") == 0, "shift amount 15 accepted");
    CHECK(assemble("MOV R0, [0x10]\n") != 0, "MOV from memory rejected (use LOAD)");
    CHECK(assemble("LOAD R0, R1\n") != 0, "LOAD from a register rejected (use MOV)");
    CHECK(assemble("ADD R0\n") != 0 && error_says("takes 2 operand(s), found 1"), "missing operand rejected");
    CHECK(assemble("HALT R0\n") != 0, "extra operand rejected");
    CHECK(assemble("PUSH #1\n") != 0, "PUSH immediate rejected");
    CHECK(assemble("OUT R0, [0x0004]\n") != 0 && error_says("outside the MMIO window"),
          "OUT to a RAM address rejected");
    CHECK(assemble("m: .string \"abc\nHALT\n") != 0 && error_says("missing its closing quote"),
          "regression: unterminated .string rejected");
    CHECK(ctx->errors == 1, "one error reported for one bad line");
    CHECK(assemble("HALT\n") == 0 && last_error[0] == '\0', "valid source reports no error");
}

static void test_isa_table(void) {
    char text[48];
    CHECK(isa_count() == NUM_OPCODES, "table has one row per opcode");
    for (int i = 0; i < isa_count(); i++) {
        const IsaEntry *e = isa_entry(i);
        CHECK(e->opcode == (Opcode)i && isa_lookup((uint8_t)i) == e, "table is in opcode order");
        CHECK(isa_find(e->mnemonic) == e, "lookup by mnemonic");
    }
    CHECK(isa_lookup(0x1F) == NULL && isa_lookup(0x3F) == NULL, "undefined opcodes return NULL");

    char fields[20], bits[18];
    isa_format_fields(0x0905, fields);
    CHECK(strcmp(fields, "000010 01 00 000101") == 0, "field split of MOV R0,#5");
    isa_format_bits16(0x0905, bits);
    CHECK(strcmp(bits, "00001001 00000101") == 0, "16-bit binary");
    CHECK(isa_disassemble(0x0905, 0, text, sizeof(text)) == 2 && strcmp(text, "MOV R0, #5") == 0,
          "disassemble MOV R0, #5");
    CHECK(isa_disassemble(0x6600, 0x200C, text, sizeof(text)) == 4 &&
          strcmp(text, "CALL 0x200C") == 0, "disassemble CALL");
    CHECK(isa_disassemble(0xFC00, 0, text, sizeof(text)) == 2 && strcmp(text, "??? (invalid)") == 0,
          "undefined opcode disassembles as invalid");
}

/* Every example encoding in the ISA table: disassemble, assemble
   the text again, and compare words. */
static void test_round_trip(void) {
    int failures = 0;
    for (int i = 0; i < isa_count(); i++) {
        const IsaEntry *e = isa_entry(i);
        uint16_t w = MAKE_INSTR(e->opcode, e->ex_mode, e->ex_dst, e->ex_src);
        char text[64];
        int size = isa_disassemble(w, e->ex_ext, text, sizeof(text));
        strcat(text, "\n");
        if (!isa_is_valid(w) || assemble(text) != 0 || (int)ctx->output_size != size ||
            out_word(0) != w || (size == 4 && out_word(1) != e->ex_ext)) {
            printf("  round trip failed for %s", text);
            failures++;
        }
    }
    CHECK(failures == 0, "all 31 example encodings round-trip: binary -> text -> binary");
}

int main(void) {
    ctx = asm_new("test");
    errors = tmpfile();
    if (!ctx || !errors) return 1;
    test_parsers();
    test_lexer();
    test_encoding();
    test_errors();
    test_isa_table();
    test_round_trip();
    fclose(errors);
    asm_free(ctx);
    return check_summary("test_assembler");
}
