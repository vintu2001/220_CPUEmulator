/* Unit tests for the CPU: clock phases, every instruction, the ALU
   latch, the stack, bus traffic, and faults. */
#include <string.h>
#include "check.h"
#include "cpu.h"
#include "isa_table.h"

static Memory mem;
static Bus    bus;
static CPU    cpu;

/* Fresh machine with `words` loaded at 0x2000 */
static void load(const uint16_t *words, int count) {
    mem_init(&mem);
    mem.capture_output = 1;
    bus_init(&bus, &mem);
    cpu_init(&cpu, &bus);
    for (int i = 0; i < count; i++)
        mem_write_word(&mem, (uint16_t)(CODE_SEG_BASE + 2 * i), words[i]);
}

#define LOAD(...) do { const uint16_t p_[] = { __VA_ARGS__ }; \
                       load(p_, (int)(sizeof(p_) / sizeof(p_[0]))); } while (0)

#define I(op, mode, dst, src) MAKE_INSTR(op, mode, dst, src)
#define HALT I(OP_HALT, MODE_REG, 0, 0)

static void test_init(void) {
    LOAD(HALT);
    CHECK(cpu.pc == 0x2000 && cpu.sp == 0x2000, "init: PC = 0x2000, SP = 0x2000 (empty stack)");
    CHECK(cpu.next_phase == PHASE_FETCH, "init: next phase is FETCH");
    CHECK(cpu.clock_ticks == 0 && cpu.instruction_count == 0, "init: counters zero");
    CHECK(cpu.max_instructions == CPU_DEFAULT_MAX_INSTRUCTIONS, "init: default instruction limit");
    CHECK(!cpu.halted && cpu.fault == FAULT_NONE && !cpu.alu.active, "init: running, no fault");
}

static void test_phases_two_byte(void) {
    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 5), HALT);

    cpu_tick(&cpu);
    CHECK(cpu.last_phase == PHASE_FETCH && cpu.next_phase == PHASE_DECODE, "tick 1 is FETCH");
    CHECK(cpu.mar == 0x2000 && cpu.mdr == 0x0905 && cpu.ir == 0x0905,
          "FETCH: MAR <- PC, MDR <- RAM, IR <- MDR");
    CHECK(cpu.pc == 0x2002, "FETCH: PC += 2");
    CHECK(bus.log_count == 1 && bus.log[0].control == BUS_READ && bus.log[0].address == 0x2000,
          "FETCH: one bus read at PC");
    CHECK(cpu.registers[0] == 0, "FETCH: no register written yet");

    cpu_tick(&cpu);
    CHECK(cpu.last_phase == PHASE_DECODE && cpu.next_phase == PHASE_EXECUTE, "tick 2 is DECODE");
    CHECK(cpu.decoded.opcode == OP_MOV && cpu.decoded.mode == MODE_IMM &&
          cpu.decoded.dst == 0 && cpu.decoded.src == 5 && !cpu.decoded.has_ext,
          "DECODE: fields split from IR");
    CHECK(cpu.pc == 0x2002 && bus.log_count == 0, "DECODE: no extension word, no bus traffic");
    CHECK(cpu.registers[0] == 0, "DECODE: no register written yet");

    cpu_tick(&cpu);
    CHECK(cpu.last_phase == PHASE_EXECUTE && cpu.next_phase == PHASE_FETCH, "tick 3 is EXECUTE");
    CHECK(cpu.registers[0] == 5, "EXECUTE: R0 = 5");
    CHECK(cpu.clock_ticks == 3 && cpu.instruction_count == 1, "one instruction = three ticks");
}

static void test_phases_four_byte(void) {
    LOAD(I(OP_STORE, MODE_DIRECT, REG_R0, 0), 0x0004, HALT);
    cpu.registers[0] = 12;

    cpu_tick(&cpu);
    CHECK(cpu.pc == 0x2002, "4-byte: FETCH leaves PC at the extension word");
    cpu_tick(&cpu);
    CHECK(cpu.decoded.has_ext && cpu.decoded.ext == 0x0004, "4-byte: DECODE reads extension word");
    CHECK(cpu.pc == 0x2004, "4-byte: DECODE advances PC past it");
    CHECK(bus.log_count == 1 && bus.log[0].address == 0x2002, "4-byte: DECODE bus read at 0x2002");
    CHECK(mem_read_word(&mem, 0x0004) == 0, "4-byte: RAM unchanged before EXECUTE");
    cpu_tick(&cpu);
    CHECK(mem_read_word(&mem, 0x0004) == 12, "STORE writes RAM in EXECUTE");
    CHECK(bus.log_count == 1 && bus.log[0].control == BUS_WRITE && bus.log[0].address == 0x0004 &&
          bus.log[0].data == 12, "EXECUTE: one bus write");
    CHECK(cpu.mar == 0x0004 && cpu.mdr == 12, "data access goes through MAR and MDR");
}

static void test_alu_latch(void) {
    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 5), I(OP_MOV, MODE_IMM, REG_R1, 7),
         I(OP_ADD, MODE_REG, REG_R0, REG_R1), I(OP_CMP, MODE_IMM, REG_R0, 12),
         I(OP_MUL, MODE_REG, REG_R0, REG_R1),
         I(OP_JMP, MODE_DIRECT, 0, 0), 0x2010, HALT, HALT);

    cpu_step(&cpu);
    CHECK(!cpu.alu.active, "MOV leaves the ALU idle");
    cpu_step(&cpu);
    cpu_step(&cpu);
    CHECK(cpu.alu.active && cpu.alu.op == ALU_ADD && cpu.alu.a == 5 && cpu.alu.b == 7 &&
          cpu.alu.result == 12 && cpu.registers[0] == 12, "ADD latch: A=5 B=7 result=12");
    cpu_step(&cpu);
    CHECK(cpu.alu.op == ALU_CMP && cpu.alu.result == 0 && (cpu.flags & FLAG_Z) &&
          cpu.registers[0] == 12, "CMP latch sets Z and keeps R0");
    cpu_step(&cpu);
    CHECK(cpu.alu.op == ALU_MUL && cpu.alu.result == 84 && cpu.registers[0] == 84,
          "MUL latch: 12*7 = 84");
    cpu_tick(&cpu);
    CHECK(!cpu.alu.active, "FETCH clears the ALU latch");
    cpu_tick(&cpu);
    cpu_tick(&cpu);
    CHECK(!cpu.alu.active && cpu.pc == 0x2010, "JMP does not use the ALU");
}

static void test_data_movement(void) {
    LOAD(I(OP_MOV, MODE_IMM, REG_R2, 0x3F),          /* #-1 */
         I(OP_MOV, MODE_REG, REG_R3, REG_R2),
         I(OP_MOVW, MODE_DIRECT, REG_R1, 0), 0x0050,
         I(OP_STORE, MODE_INDIRECT, REG_R3, REG_R1),
         I(OP_LOAD, MODE_INDIRECT, REG_R0, REG_R1),
         I(OP_LOAD, MODE_DIRECT, REG_R2, 0), 0x0050,
         I(OP_LOADB, MODE_INDIRECT, REG_R3, REG_R1),
         HALT);
    cpu_run(&cpu);
    CHECK(!cpu.fault, "data movement program runs");
    CHECK(cpu.registers[1] == 0x0050, "MOVW loads a 16-bit constant");
    CHECK(mem_read_word(&mem, 0x0050) == 0xFFFF, "MOV #-1 sign-extends; STORE [R1] writes it");
    CHECK(cpu.registers[0] == 0xFFFF && cpu.registers[2] == 0xFFFF, "LOAD indirect and direct");
    CHECK(cpu.registers[3] == 0x00FF, "LOADB reads one byte, zero-extended");
    CHECK(cpu.flags == 0, "data movement does not change FLAGS");
}

static void test_arithmetic_and_logic(void) {
    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 10),
         I(OP_SUB, MODE_IMM, REG_R0, 3),               /* 7     */
         I(OP_INC, MODE_REG, REG_R0, 0),               /* 8     */
         I(OP_DEC, MODE_REG, REG_R0, 0),               /* 7     */
         I(OP_SHL, MODE_IMM, REG_R0, 2),               /* 28    */
         I(OP_SHR, MODE_IMM, REG_R0, 1),               /* 14    */
         I(OP_MOV, MODE_IMM, REG_R1, 6),
         I(OP_AND, MODE_REG, REG_R0, REG_R1),          /* 6     */
         I(OP_OR,  MODE_IMM, REG_R0, 1),               /* 7     */
         I(OP_XOR, MODE_IMM, REG_R0, 7),               /* 0, Z  */
         HALT);
    cpu_run(&cpu);
    CHECK(cpu.registers[0] == 0 && (cpu.flags & FLAG_Z), "SUB INC DEC SHL SHR AND OR XOR chain");
    LOAD(I(OP_NOT, MODE_REG, REG_R0, 0), HALT);
    cpu_run(&cpu);
    CHECK(cpu.registers[0] == 0xFFFF && (cpu.flags & FLAG_N), "NOT 0 = 0xFFFF sets N");

    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 2), I(OP_ADD, MODE_DIRECT, REG_R0, 0), 0x0010, HALT);
    mem_write_word(&mem, 0x0010, 40);
    cpu_run(&cpu);
    CHECK(cpu.registers[0] == 42, "ADD with a memory operand [addr]");
}

static void test_branches(void) {
    /* Each case: set FLAGS, run a branch to 0x2010, see where PC lands. */
    struct { uint8_t op; uint8_t flags; int taken; const char *msg; } cases[] = {
        { OP_JZ,  FLAG_Z, 1, "JZ taken when Z=1" },       { OP_JZ,  0, 0, "JZ falls through when Z=0" },
        { OP_JNZ, 0,      1, "JNZ taken when Z=0" },      { OP_JNZ, FLAG_Z, 0, "JNZ falls through when Z=1" },
        { OP_JL,  FLAG_N, 1, "JL taken when N!=V" },      { OP_JL,  FLAG_N | FLAG_V, 0, "JL not taken when N=V" },
        { OP_JL,  FLAG_V, 1, "JL uses N xor V (overflow case)" },
        { OP_JGE, 0,      1, "JGE taken when N=V" },      { OP_JGE, FLAG_N, 0, "JGE not taken when N!=V" },
        { OP_JC,  FLAG_C, 1, "JC taken when C=1" },       { OP_JC,  0, 0, "JC falls through when C=0" },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        LOAD(I(cases[i].op, MODE_DIRECT, 0, 0), 0x2010, HALT);
        cpu.flags = cases[i].flags;
        cpu_step(&cpu);
        CHECK(cpu.pc == (cases[i].taken ? 0x2010 : 0x2004), cases[i].msg);
    }
}

static void test_stack_call_ret(void) {
    /* 0x2000 CALL 0x2008; 0x2004 HALT; 0x2006 NOP; 0x2008 PUSH R0; POP R1; RET */
    LOAD(I(OP_CALL, MODE_DIRECT, 0, 0), 0x2008, HALT, I(OP_NOP, MODE_REG, 0, 0),
         I(OP_PUSH, MODE_REG, REG_R0, 0), I(OP_POP, MODE_REG, REG_R1, 0), I(OP_RET, MODE_REG, 0, 0));
    cpu.registers[0] = 0xBEEF;

    cpu_tick(&cpu);
    cpu_tick(&cpu);
    CHECK(bus.log_count == 1 && bus.log[0].address == 0x2002, "CALL: DECODE reads the target");
    cpu_tick(&cpu);
    CHECK(bus.log_count == 1 && bus.log[0].control == BUS_WRITE && bus.log[0].address == 0x1FFE &&
          bus.log[0].data == 0x2004, "CALL: EXECUTE writes the return address");
    CHECK(cpu.pc == 0x2008 && cpu.sp == 0x1FFE, "CALL: PC = target, SP = 0x1FFE (aligned)");
    CHECK(cpu_stack_tag(&cpu, 0x1FFE) == STACK_TAG_RETURN, "CALL tags the word as a return address");

    cpu_step(&cpu);
    CHECK(cpu.sp == 0x1FFC && mem_read_word(&mem, 0x1FFC) == 0xBEEF &&
          cpu_stack_tag(&cpu, 0x1FFC) == STACK_TAG_SAVED_R0, "PUSH R0 stores and tags");
    CHECK(cpu.stack_low_water == 0x1FFC, "low-water mark follows SP");
    cpu_step(&cpu);
    CHECK(cpu.registers[1] == 0xBEEF && cpu.sp == 0x1FFE, "POP R1 restores");
    cpu_step(&cpu);
    CHECK(cpu.pc == 0x2004 && cpu.sp == 0x2000, "RET returns and empties the stack");
    cpu_step(&cpu);
    CHECK(cpu.halted && !cpu.fault, "halts normally");
}

static void test_io(void) {
    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 1), I(OP_OUT, MODE_DIRECT, REG_R0, 0), MMIO_TIMER_CTRL,
         I(OP_NOP, MODE_REG, 0, 0), I(OP_IN, MODE_DIRECT, REG_R1, 0), MMIO_TIMER_COUNT,
         I(OP_MOVW, MODE_DIRECT, REG_R2, 0), '!', I(OP_OUT, MODE_DIRECT, REG_R2, 0), MMIO_STDOUT, HALT);
    cpu_run(&cpu);
    CHECK(cpu.registers[1] == 2, "timer counts one tick per instruction (NOP and IN)");
    CHECK(mem.output_len == 1 && mem.output[0] == '!', "OUT to 0xF002 prints a character");
}

static void test_faults(void) {
    LOAD(0xFC00);                                       /* opcode 0x3F */
    cpu_run(&cpu);
    CHECK(cpu.halted && cpu.fault == FAULT_BAD_OPCODE, "undefined opcode faults");

    LOAD(I(OP_MOV, MODE_DIRECT, REG_R0, 0), 0x0000);
    cpu_run(&cpu);
    CHECK(cpu.fault == FAULT_BAD_MODE, "MOV with DIRECT mode faults (use LOAD)");

    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 1), I(OP_MOV, MODE_IMM, REG_R1, 3),
         I(OP_SHL, MODE_REG, REG_R0, REG_R1), HALT);
    cpu_run(&cpu);
    CHECK(cpu.fault == FAULT_BAD_MODE && cpu.registers[0] == 1,
          "regression: SHL R0, R1 faults instead of shifting by the register number");

    LOAD(I(OP_SHL, MODE_IMM, REG_R0, 20), HALT);
    cpu_run(&cpu);
    CHECK(cpu.fault == FAULT_BAD_SHIFT, "shift amount above 15 faults");

    LOAD(I(OP_JMP, MODE_DIRECT, 0, 0), 0x2000);         /* jump to itself forever */
    cpu.max_instructions = 50;
    cpu_run(&cpu);
    CHECK(cpu.fault == FAULT_INSTRUCTION_LIMIT && cpu.instruction_count == 50,
          "regression: endless loop stops at the instruction limit");

    LOAD(I(OP_RET, MODE_REG, 0, 0));
    cpu_run(&cpu);
    CHECK(cpu.fault == FAULT_STACK_UNDERFLOW && cpu.sp == 0x2000, "RET on empty stack faults");

    LOAD(I(OP_PUSH, MODE_REG, REG_R0, 0));
    cpu.sp = STACK_SEG_BASE;
    cpu_run(&cpu);
    CHECK(cpu.fault == FAULT_STACK_OVERFLOW && cpu.sp == STACK_SEG_BASE,
          "PUSH below 0x1000 faults without writing");

    LOAD(I(OP_OUT, MODE_DIRECT, REG_R0, 0), 0x0004);
    cpu_run(&cpu);
    CHECK(cpu.fault == FAULT_BAD_PORT && mem_read_word(&mem, 0x0004) == 0,
          "OUT to a RAM address faults");

    LOAD(HALT);
    cpu_run(&cpu);
    CHECK(cpu.halted && cpu.fault == FAULT_NONE, "HALT is not a fault");
}

/* The "Flags changed" column of the ISA table must match what the CPU does */
static void test_flags_column(void) {
    /* Instructions marked "unchanged" keep all four flags */
    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 5), I(OP_STORE, MODE_DIRECT, REG_R0, 0), 0x0010,
         I(OP_LOAD, MODE_DIRECT, REG_R1, 0), 0x0010, I(OP_PUSH, MODE_REG, REG_R0, 0),
         I(OP_POP, MODE_REG, REG_R2, 0), I(OP_MOVW, MODE_DIRECT, REG_R3, 0), 0x1234,
         I(OP_JMP, MODE_DIRECT, 0, 0), 0x2016, HALT);
    cpu.flags = FLAG_Z | FLAG_N | FLAG_C | FLAG_V;
    cpu_run(&cpu);
    CHECK(!cpu.fault && cpu.flags == (FLAG_Z | FLAG_N | FLAG_C | FLAG_V),
          "MOV STORE LOAD PUSH POP MOVW JMP leave FLAGS unchanged");

    /* "Z N C, V=0": V is cleared */
    LOAD(I(OP_MUL, MODE_IMM, REG_R0, 3), HALT);
    cpu.flags = FLAG_V;
    cpu_run(&cpu);
    CHECK(!(cpu.flags & FLAG_V), "MUL clears V");
    LOAD(I(OP_SHL, MODE_IMM, REG_R0, 1), HALT);
    cpu.flags = FLAG_V;
    cpu_run(&cpu);
    CHECK(!(cpu.flags & FLAG_V), "SHL clears V");

    /* "Z N, C=V=0": C and V are cleared */
    LOAD(I(OP_OR, MODE_IMM, REG_R0, 1), HALT);
    cpu.flags = FLAG_C | FLAG_V;
    cpu_run(&cpu);
    CHECK(cpu.flags == 0, "OR clears C and V");

    /* Every ALU instruction is marked with the flags it writes, and only those */
    static const uint8_t alu_ops[] = { OP_ADD, OP_SUB, OP_MUL, OP_INC, OP_DEC, OP_AND, OP_OR,
                                       OP_XOR, OP_NOT, OP_SHL, OP_SHR, OP_CMP };
    int ok = 1;
    for (int op = 0; op < NUM_OPCODES; op++) {
        int is_alu = 0;
        for (size_t i = 0; i < sizeof(alu_ops); i++) is_alu |= alu_ops[i] == op;
        const char *fl = isa_lookup((uint8_t)op)->flags;
        if (is_alu == (strcmp(fl, "unchanged") == 0)) ok = 0;
    }
    CHECK(ok, "ISA table marks exactly the 12 ALU instructions as changing FLAGS");
}

static void check_message(const char *want, const char *what) {
    char text[160];
    cpu_fault_message(&cpu, text, sizeof(text));
    CHECK(strcmp(text, want) == 0, what);
    if (strcmp(text, want) != 0) printf("        got: %s\n", text);
}

static void test_fault_messages(void) {
    LOAD(HALT);
    cpu_run(&cpu);
    check_message("no fault", "message when there is no fault");

    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 1), I(OP_SHL, MODE_IMM, REG_R0, 20), HALT);
    cpu_run(&cpu);
    check_message("0x2002 SHL R0, #20: shift amount outside 0..15",
                  "fault message names the instruction and its address");

    LOAD(0xFC00);
    cpu_run(&cpu);
    check_message("0x2000 word 0xFC00: opcode 0x3F is undefined", "undefined opcode message");

    LOAD(I(OP_MOV, MODE_DIRECT, REG_R0, 0), 0x0000);
    cpu_run(&cpu);
    check_message("0x2000 word 0x0A00: MOV does not allow mode DIRECT", "bad mode message");

    LOAD(I(OP_NOP, MODE_REG, 0, 0), I(OP_POP, MODE_REG, REG_R1, 0));
    cpu_run(&cpu);
    check_message("0x2002 POP R1: stack underflow (POP or RET with an empty stack)",
                  "stack underflow message");

    LOAD(I(OP_OUT, MODE_DIRECT, REG_R0, 0), 0x0004);
    cpu_run(&cpu);
    check_message("0x2000 OUT R0, [0x0004]: IN/OUT address outside the MMIO window 0xF000-0xF0FF",
                  "bad port message shows the extension word");

    LOAD(I(OP_JMP, MODE_DIRECT, 0, 0), 0x2000);
    cpu.max_instructions = 50;
    cpu_run(&cpu);
    check_message("0x2000, after 50 instructions: instruction limit reached (program did not halt)",
                  "instruction limit message");
}

static void test_loop_program(void) {
    /* R0 counts 0..3: MOV, INC, CMP, JNZ, HALT */
    LOAD(I(OP_MOV, MODE_IMM, REG_R0, 0), I(OP_INC, MODE_REG, REG_R0, 0),
         I(OP_CMP, MODE_IMM, REG_R0, 3), I(OP_JNZ, MODE_DIRECT, 0, 0), 0x2002, HALT);
    uint64_t n = cpu_run(&cpu);
    CHECK(cpu.registers[0] == 3 && cpu.halted && !cpu.fault, "loop counts to 3");
    CHECK(n == 11 && cpu.clock_ticks == 33, "11 instructions, 33 clock ticks");
}

int main(void) {
    test_init();
    test_phases_two_byte();
    test_phases_four_byte();
    test_alu_latch();
    test_data_movement();
    test_arithmetic_and_logic();
    test_branches();
    test_stack_call_ret();
    test_io();
    test_faults();
    test_flags_column();
    test_fault_messages();
    test_loop_program();
    return check_summary("test_cpu");
}
