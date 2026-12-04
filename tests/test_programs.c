/* End-to-end tests: assemble every example, check that each hand-encoded
   .mc file matches the assembler byte for byte, run the programs, and
   check the sim16 command-line tool (exit codes and layout output).
   Run from the repository root (make test does this). */
#include <stdlib.h>
#include <string.h>
#include "assembler.h"
#include "check.h"
#include "cpu.h"
#include "loader.h"

#define WORK "build/test"

static AsmContext *ctx;
static Memory mem;
static Bus    bus;
static CPU    cpu;

/* Assemble a file in-process into ctx->output */
static int assemble_path(const char *path) {
    asm_init(ctx);
    ctx->source_name = path;
    return (lex_file(ctx, path) >= 0 && asm_assemble(ctx) == 0) ? 0 : -1;
}

/* Load bytes into a fresh machine and run to HALT */
static void run_bytes(const uint8_t *program, uint32_t size) {
    mem_init(&mem);
    mem.capture_output = 1;
    bus_init(&bus, &mem);
    cpu_init(&cpu, &bus);
    cpu_load(&cpu, program, size);
    cpu_run(&cpu);
}

static uint16_t ram(uint16_t addr) { return mem_read_word(&mem, addr); }

/* .asm and hand-written .mc must produce identical machine code */
static void check_pair(const char *stem) {
    char asm_path[128], mc_path[128], msg[320], err[200];
    static uint8_t mc[CODE_SEG_SIZE];
    uint32_t mc_size = 0;
    snprintf(asm_path, sizeof(asm_path), "%s.asm", stem);
    snprintf(mc_path, sizeof(mc_path), "%s.mc", stem);

    snprintf(msg, sizeof(msg), "%s assembles", asm_path);
    CHECK(assemble_path(asm_path) == 0, msg);
    snprintf(msg, sizeof(msg), "%s loads", mc_path);
    int loaded = loader_load_file(mc_path, mc, sizeof(mc), &mc_size, err, sizeof(err)) == 0;
    CHECK(loaded, msg);
    if (!loaded) printf("        %s\n", err);
    snprintf(msg, sizeof(msg), "hand-encoded %s equals assembled %s byte for byte", mc_path, asm_path);
    CHECK(loaded && mc_size == ctx->output_size && memcmp(mc, ctx->output, mc_size) == 0, msg);
    run_bytes(mc, mc_size);
}

static void test_cpu_design_examples(void) {
    check_pair("examples/cpu_design/add");
    CHECK(cpu.halted && !cpu.fault && ram(0x0000) == 5 && ram(0x0002) == 7 && ram(0x0004) == 12,
          "add: a = 5, b = 7, sum = 12");
    CHECK(cpu.instruction_count == 9 && cpu.clock_ticks == 27, "add: 9 instructions, 27 clock ticks");

    check_pair("examples/cpu_design/multiply");
    CHECK(cpu.halted && !cpu.fault && ram(0x0004) == 42, "multiply: product = 42");

    check_pair("examples/cpu_design/power");
    CHECK(cpu.halted && !cpu.fault && ram(0x0000) == 64, "power: 8^2 = 64");
    CHECK(cpu.instruction_count == 12, "power: 12 instructions");
}

static void test_recursive_multiply(void) {
    check_pair("examples/program_layout/recursive_multiply");
    CHECK(cpu.halted && !cpu.fault && ram(0x0000) == 18, "recursive multiply: result = 6 x 3 = 18");
    CHECK(cpu.sp == STACK_INIT_SP, "recursive multiply: stack empty at the end");
    CHECK(cpu.stack_low_water == 0x1FF2, "recursive multiply: lowest SP = 0x1FF2 (14 bytes)");
    CHECK(cpu.instruction_count == 33, "recursive multiply: 33 instructions");

    /* Re-run and stop after each CALL to check arguments and frames */
    static uint8_t program[64];
    uint32_t size = ctx->output_size;
    memcpy(program, ctx->output, size);
    mem_init(&mem);
    bus_init(&bus, &mem);
    cpu_init(&cpu, &bus);
    cpu_load(&cpu, program, size);
    int calls = 0, args_ok = 1;
    uint16_t sp_at_call[8] = { 0 };
    while (!cpu.halted) {
        cpu_step(&cpu);
        if (cpu.decoded.opcode != OP_CALL) continue;
        if (calls < 8) {
            sp_at_call[calls] = cpu.sp;
            if (cpu.registers[0] != 6 || cpu.registers[1] != 3 - calls) args_ok = 0;
        }
        calls++;
        if (calls == 4) {
            static const uint16_t words[7] = { 0x201C, 6, 0x201C, 6, 0x201C, 6, 0x2008 };
            int frames_ok = 1;
            for (int i = 0; i < 7; i++) {
                uint16_t a = (uint16_t)(0x1FF2 + 2 * i);
                StackTag want = (i % 2 == 0) ? STACK_TAG_RETURN : STACK_TAG_SAVED_R0;
                if (ram(a) != words[i] || cpu_stack_tag(&cpu, a) != want) frames_ok = 0;
            }
            CHECK(frames_ok, "recursive multiply: at depth 4 the stack holds 4 return addresses and 3 saved a");
        }
    }
    CHECK(calls == 4, "recursive multiply: 4 CALLs (main plus 3 recursive)");
    CHECK(args_ok, "recursive multiply: calls are multiply(6, 3), (6, 2), (6, 1), (6, 0)");
    CHECK(sp_at_call[0] == 0x1FFE && sp_at_call[1] == 0x1FFA && sp_at_call[3] == 0x1FF2,
          "recursive multiply: each recursive call adds 4 bytes to the stack");
}

/* ── Command-line tools ────────────────────────────────────── */

static int sh(const char *cmd) { return system(cmd); }

static int file_count(const char *path, const char *needle) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    int n = 0;
    while (fgets(line, sizeof(line), f)) n += strstr(line, needle) != NULL;
    fclose(f);
    return n;
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (f) { fputs(text, f); fclose(f); }
}

static void test_cli(void) {
    CHECK(sh("mkdir -p " WORK) == 0, "create " WORK);

    CHECK(sh("./bin/sim16 run examples/cpu_design/add.mc > " WORK "/run.txt") == 0,
          "sim16 run exits 0 on HALT");
    CHECK(sh("./bin/sim16 step examples/cpu_design/add.mc --ram 0x0000:6 "
             "--name 0x0004=sum > " WORK "/step.txt") == 0, "sim16 step exits 0");
    CHECK(file_count(WORK "/step.txt", "  FETCH  ") == 9 &&
          file_count(WORK "/step.txt", "  DECODE  ") == 9 &&
          file_count(WORK "/step.txt", "  EXECUTE  ") == 9, "step shows 3 phases for each of 9 instructions");
    CHECK(file_count(WORK "/step.txt", "sum = 12") == 1, "step reports sum = 12");

    CHECK(sh("./bin/sim16 layout examples/program_layout/recursive_multiply.mc --call multiply "
             "--args 2 --name 0x0000=result > " WORK "/layout-rm.txt") == 0, "sim16 layout exits 0");
    CHECK(file_count(WORK "/layout-rm.txt", "SNAPSHOT ") == 6,
          "recursive multiply layout: 6 snapshots (load, 4 calls, end)");
    CHECK(file_count(WORK "/layout-rm.txt", "multiply(6, 0) starts, depth 4") == 1,
          "recursive multiply layout: deepest call shown with its arguments");
    CHECK(file_count(WORK "/layout-rm.txt", "result = 18") == 1, "recursive multiply layout: result = 18");
    CHECK(file_count(WORK "/layout-rm.txt", "  DATA   0x0000") == 6 &&
          file_count(WORK "/layout-rm.txt", "  HEAP   0x0800") == 6 &&
          file_count(WORK "/layout-rm.txt", "  STACK  0x1000") == 6 &&
          file_count(WORK "/layout-rm.txt", "  CODE   0x2000") == 6,
          "recursive multiply layout: four segments in every snapshot");

    CHECK(sh("./bin/sim16 isa > " WORK "/isa.txt") == 0 &&
          file_count(WORK "/isa.txt", "000010  0x02  MOV") == 1, "sim16 isa prints binary opcodes");

    /* Faults must give a nonzero exit status */
    write_file(WORK "/bad-opcode.mc", "1111110000000000\n");
    CHECK(sh("./bin/sim16 run " WORK "/bad-opcode.mc > /dev/null") != 0,
          "regression: undefined opcode exits nonzero");
    write_file(WORK "/loop.mc", "0x4E00\n0x2000\n");      /* JMP 0x2000 */
    CHECK(sh("./bin/sim16 run " WORK "/loop.mc --max-instructions 1000 > /dev/null") != 0,
          "regression: endless loop stops and exits nonzero");
    write_file(WORK "/shl.mc", "000010 01 00 000001\n0x4114\n0x0400\n");   /* SHL R0, #20 */
    CHECK(sh("./bin/sim16 run " WORK "/shl.mc > " WORK "/shl.txt") != 0 &&
          file_count(WORK "/shl.txt", "STOPPED (CPU fault): 0x2002 SHL R0, #20: shift amount outside 0..15") == 1,
          "sim16 reports the faulting instruction by address and text");
    CHECK(sh("./bin/sim16 isa > " WORK "/isa2.txt") == 0 &&
          file_count(WORK "/isa2.txt", "MOV Rd, Rs|#imm6        unchanged") == 1 &&
          file_count(WORK "/isa2.txt", "ADD Rd, src             Z N C V") == 1,
          "sim16 isa shows the Flags changed column");
    write_file(WORK "/broken.mc", "0905\nnot a word\n");
    CHECK(sh("./bin/sim16 run " WORK "/broken.mc > /dev/null 2>&1") != 0, "malformed .mc exits nonzero");
    CHECK(sh("./bin/sim16 run no-such-file.bin > /dev/null 2>&1") != 0, "missing file exits nonzero");
    CHECK(sh("./bin/sim16 run examples/cpu_design/add.mc --bogus > /dev/null 2>&1") != 0,
          "unknown option exits nonzero");

    write_file(WORK "/typo.asm", "MOV R0, #1\nTYPO R1\nHALT\n");
    CHECK(sh("./bin/sim16asm " WORK "/typo.asm " WORK "/typo.bin > /dev/null 2>&1") != 0,
          "sim16asm rejects an unknown instruction");
    CHECK(sh("./bin/sim16asm examples/cpu_design/add.asm " WORK "/add.bin > /dev/null") == 0,
          "sim16asm writes a .bin file");
    CHECK(sh("./bin/sim16 run " WORK "/add.bin > /dev/null") == 0, "sim16 runs an assembled .bin");
}

int main(void) {
    ctx = asm_new("test");
    if (!ctx) return 1;
    test_cpu_design_examples();
    test_recursive_multiply();
    test_cli();
    asm_free(ctx);
    return check_summary("test_programs");
}
