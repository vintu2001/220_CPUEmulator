/* Unit tests for the text display (RAM rows, CPU panel, clock ticks)
   and the .mc machine-code loader. */
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "display.h"
#include "loader.h"

static Memory mem, prev;
static Bus    bus;
static CPU    cpu;
static char   text[16384];

/* Capture what `print` writes into the global `text` buffer */
#define CAPTURE(print) do {                                   \
    FILE *f_ = tmpfile();                                     \
    print;                                                    \
    rewind(f_);                                               \
    size_t n_ = fread(text, 1, sizeof(text) - 1, f_);         \
    text[n_] = '\0';                                          \
    fclose(f_);                                               \
} while (0)

static void reset(void) {
    mem_init(&mem);
    mem.capture_output = 1;
    bus_init(&bus, &mem);
    cpu_init(&cpu, &bus);
}

static void test_ram_rows(void) {
    reset();
    prev = mem;
    mem_write_word(&mem, 0x0004, 0x000C);
    mem_write_word(&mem, 0x0006, 0x0040);
    RamName names[] = { { 0x0004, "sum" } };
    RamView v = { &cpu, &mem, &prev, 0, NULL, names, 1, NULL, 0, NULL };

    CAPTURE(display_ram_rows(f_, &v, 0x0002, 6, ""));
    char *lines[3];
    lines[0] = strtok(text, "\n");
    lines[1] = strtok(NULL, "\n");
    lines[2] = strtok(NULL, "\n");
    CHECK(lines[0] && lines[1] && lines[2] && !strtok(NULL, "\n"), "three rows for 6 bytes");
    CHECK(lines[0] && lines[0][0] == ' ', "unchanged row has no '*'");
    CHECK(lines[1] && strcmp(lines[1],
          "* Data   0x0004  0C 00  00001100 00000000  ..     0x000C       12  sum") == 0,
          "changed row: '*', hex, binary, ASCII, word, decimal, name");
    CHECK(lines[2] && strstr(lines[2], "40 00  01000000 00000000  @.") != NULL,
          "0x40 shows as '@' in the ASCII column");

    CAPTURE(display_ram_rows(f_, &v, 0x0005, 2, ""));
    CHECK(strstr(text, "0x0004") != NULL, "odd base rounds down to a word boundary");
}

static void test_stack_and_code_meaning(void) {
    reset();
    mem_write_word(&mem, 0x2000, MAKE_INSTR(OP_CALL, MODE_DIRECT, 0, 0));
    mem_write_word(&mem, 0x2002, 0x2006);
    mem_write_word(&mem, 0x2004, MAKE_INSTR(OP_HALT, MODE_REG, 0, 0));
    mem_write_word(&mem, 0x2006, MAKE_INSTR(OP_PUSH, MODE_REG, REG_R0, 0));
    uint8_t kinds[4];
    display_code_map(&mem, 8, kinds);
    CHECK(kinds[0] == CODE_WORD_INSTR && kinds[1] == CODE_WORD_EXT &&
          kinds[2] == CODE_WORD_INSTR && kinds[3] == CODE_WORD_INSTR, "code map finds extension words");

    RamView v = { &cpu, &mem, NULL, 8, kinds, NULL, 0, NULL, 0, NULL };
    cpu_step(&cpu);                                    /* CALL 0x2006 */
    CAPTURE(display_ram_rows(f_, &v, 0x2000, 8, ""));
    CHECK(strstr(text, "CALL 0x2006") != NULL, "code row is disassembled");
    CHECK(strstr(text, "(extension word)") != NULL, "extension word labeled");
    CHECK(strstr(text, "PUSH R0   <- PC (next fetch)") != NULL, "PC marker on the next instruction");

    cpu_step(&cpu);                                    /* PUSH R0 */
    CAPTURE(display_ram_rows(f_, &v, 0x1FFC, 4, ""));
    CHECK(strstr(text, "saved R0 (PUSH R0)   <- SP (top of stack)") != NULL,
          "stack row names the saved register and SP");
    CHECK(strstr(text, "return address (pushed by CALL)") != NULL, "stack row names the return address");

    static uint16_t args[STACK_WORDS * 4];
    args[(0x1FFE - STACK_SEG_BASE) / 2 * 4 + 0] = 3;
    args[(0x1FFE - STACK_SEG_BASE) / 2 * 4 + 1] = 'A';
    RamView framed = v;
    framed.frame_args      = args;
    framed.frame_arg_count = 2;
    framed.call_name       = "multiply";
    CAPTURE(display_ram_rows(f_, &framed, 0x1FFC, 4, ""));
    CHECK(strstr(text, "multiply(3, 'A'): saved R0 = 0") != NULL &&
          strstr(text, "multiply(3, 'A'): return address (to 0x2004)") != NULL,
          "layout labels each stack word with its frame and arguments");

    char call[48];
    const uint16_t cargs[4] = { 6, 2, 'A', 'B' };
    display_call_text(call, sizeof(call), "multiply", cargs, 2);
    CHECK(strcmp(call, "multiply(6, 2)") == 0, "call text shows the arguments");
    display_call_text(call, sizeof(call), "f", cargs, 4);
    CHECK(strcmp(call, "f(6, 2, 'A', 'B')") == 0, "printable ASCII arguments shown as characters");
    display_call_text(call, sizeof(call), "f", cargs, 0);
    CHECK(strcmp(call, "f()") == 0, "call text with no arguments");

    cpu.sp = 0x1FFE;                                   /* as if POP ran */
    CAPTURE(display_ram_rows(f_, &v, 0x1FFC, 2, ""));
    CHECK(strstr(text, "(free) old saved R0") != NULL, "words below SP are marked free");
}

static void test_cpu_panel(void) {
    reset();
    mem_write_word(&mem, 0x2000, MAKE_INSTR(OP_MOV, MODE_IMM, REG_R0, 5));
    mem_write_word(&mem, 0x2002, MAKE_INSTR(OP_ADD, MODE_IMM, REG_R0, 7));
    CPU before = cpu;
    cpu_step(&cpu);
    CAPTURE(display_cpu(f_, &cpu, &before, ""));
    CHECK(strstr(text, "SPR  PC=0x2002*") != NULL, "SPR line marks the changed PC");
    CHECK(strstr(text, "R0=0x0005*  00000000 00000101  (5)") != NULL, "GPR in hex, binary, decimal");
    CHECK(strstr(text, "ALU  idle (MOV does not use the ALU)") != NULL, "ALU idle for MOV");

    before = cpu;
    cpu_step(&cpu);
    CAPTURE(display_cpu(f_, &cpu, &before, ""));
    CHECK(strstr(text, "ALU  ADD  A=0x0005 (5)  B=0x0007 (7)  result=0x000C (12)  flags Z=0 N=0 C=0 V=0")
          != NULL, "ALU line shows op, inputs, result, flags");

    char flags[20];
    display_flags(flags, FLAG_Z | FLAG_V);
    CHECK(strcmp(flags, "Z=1 N=0 C=0 V=1") == 0, "flag text");
}

/* Golden output: the clock-tick lines for a 3-instruction program */
static void test_tick_golden(void) {
    static const char *expected =
        "  clock   1  FETCH    MAR <- PC = 0x2000; bus READ [0x2000] -> MDR = 0x0905; IR <- MDR\n"
        "                      PC <- PC + 2 = 0x2002\n"
        "  clock   2  DECODE   IR 000010 01 00 000101 -> MOV, mode IMM, dst R0, src #5\n"
        "  clock   3  EXECUTE  R0 <- 0x0005\n"
        "  clock   4  FETCH    MAR <- PC = 0x2002; bus READ [0x2002] -> MDR = 0x1200; IR <- MDR\n"
        "                      PC <- PC + 2 = 0x2004\n"
        "  clock   5  DECODE   IR 000100 10 00 000000 -> STORE, mode DIRECT, dst R0; extension word:\n"
        "                      bus READ [0x2004] -> 0x0004; PC <- 0x2006\n"
        "  clock   6  EXECUTE  bus WRITE [0x0004] <- 0x0005\n"
        "  clock   7  FETCH    MAR <- PC = 0x2006; bus READ [0x2006] -> MDR = 0x0400; IR <- MDR\n"
        "                      PC <- PC + 2 = 0x2008\n"
        "  clock   8  DECODE   IR 000001 00 00 000000 -> HALT, mode REG\n"
        "  clock   9  EXECUTE  HALT: clock stops\n";
    reset();
    const char *mc = "000010 01 00 000101\n000100 10 00 000000\n0x0004\n0400\n";
    uint32_t size;
    char err[100];
    CHECK(loader_parse_mc(mc, mem.data + CODE_SEG_BASE, CODE_SEG_SIZE, &size, err, sizeof(err)) == 0 &&
          size == 8, "golden program parses from .mc text");

    FILE *f = tmpfile();
    while (!cpu.halted) {
        CPU before = cpu;
        cpu_tick(&cpu);
        display_tick(f, &before, &cpu);
    }
    rewind(f);
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = '\0';
    fclose(f);
    CHECK(strcmp(text, expected) == 0, "clock-tick lines match the golden output");
    if (strcmp(text, expected) != 0) printf("---- got ----\n%s-------------\n", text);
}

static void test_mc_loader(void) {
    uint8_t out[16];
    uint32_t size = 0;
    char err[160];
    const char *ok = "; header comment\n\n  000010 01 00 000101 ; MOV R0, #5\n0x1200\n00000000_00000100\r\n";
    CHECK(loader_parse_mc(ok, out, sizeof(out), &size, err, sizeof(err)) == 0 && size == 6,
          ".mc: binary, hex, underscores, comments, CRLF");
    CHECK(out[0] == 0x05 && out[1] == 0x09 && out[2] == 0x00 && out[3] == 0x12 &&
          out[4] == 0x04 && out[5] == 0x00, ".mc words stored little endian");

    CHECK(loader_parse_mc("0905\n12\n", out, sizeof(out), &size, err, sizeof(err)) != 0 &&
          strstr(err, "line 2") != NULL, ".mc: short word rejected with its line number");
    CHECK(loader_parse_mc("000010 01 00 00010\n", out, sizeof(out), &size, err, sizeof(err)) != 0,
          ".mc: 15 binary digits rejected");
    CHECK(loader_parse_mc("GHIJ\n", out, sizeof(out), &size, err, sizeof(err)) != 0,
          ".mc: non-hex digits rejected");
    CHECK(loader_parse_mc("; nothing\n\n", out, sizeof(out), &size, err, sizeof(err)) != 0,
          ".mc: file without words rejected");
    CHECK(loader_parse_mc("0001\n0002\n0003\n", out, 4, &size, err, sizeof(err)) != 0,
          ".mc: program larger than capacity rejected");
    CHECK(loader_load_file("no/such/file.mc", out, sizeof(out), &size, err, sizeof(err)) != 0,
          "missing file reported");
}

int main(void) {
    test_ram_rows();
    test_stack_and_code_meaning();
    test_cpu_panel();
    test_tick_golden();
    test_mc_loader();
    return check_summary("test_display");
}
