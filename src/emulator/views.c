#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "views.h"
#include "isa_table.h"
#include "loader.h"

#define RULE  "=============================================================================================="
#define LINE  "----------------------------------------------------------------------------------------------"
#define CODE_ROWS_MAX 64            /* bytes of Code shown per RAM block */

/* ============================================================
   A loaded machine: RAM, bus, CPU, and the program's word map
   ============================================================ */
typedef struct {
    Memory   mem;
    Bus      bus;
    CPU      cpu;
    uint32_t size;
    uint8_t  kinds[CODE_SEG_SIZE / 2];
} Machine;

static void machine_reset(Machine *m, const uint8_t *program, uint32_t size,
                          uint64_t max_instructions, int capture) {
    mem_init(&m->mem);
    m->mem.capture_output = (uint8_t)capture;
    bus_init(&m->bus, &m->mem);
    cpu_init(&m->cpu, &m->bus);
    m->cpu.max_instructions = max_instructions;
    cpu_load(&m->cpu, program, size);
    m->size = size;
    display_code_map(&m->mem, size, m->kinds);
}

/* Load opt->path into a fresh machine. Also returns the raw program. */
static Machine *machine_open(const ViewOptions *opt, int capture,
                             uint8_t **program_out) {
    uint8_t *program = malloc(CODE_SEG_SIZE);
    Machine *m = malloc(sizeof(*m));
    if (!program || !m) {
        fprintf(stderr, "emu16: out of memory\n");
        free(program);
        free(m);
        return NULL;
    }
    uint32_t size = 0;
    char err[256];
    if (loader_load_file(opt->path, program, CODE_SEG_SIZE, &size, err, sizeof(err)) != 0) {
        fprintf(stderr, "emu16: %s\n", err);
        free(program);
        free(m);
        return NULL;
    }
    machine_reset(m, program, size, opt->max_instructions, capture);
    if (program_out) *program_out = program;
    else free(program);
    return m;
}

static RamView make_view(const Machine *m, const Memory *prev, const ViewOptions *opt) {
    RamView v = { &m->cpu, &m->mem, prev, m->size, m->kinds,
                  opt->names, opt->name_count, NULL, 0, NULL };
    return v;
}

/* R0..R3 recorded for each return address, for frame labels:
   frame_args[word * 4 + register] */
static uint16_t frame_args[STACK_WORDS * 4];

static void print_named_words(FILE *f, const Machine *m, const ViewOptions *opt) {
    if (!opt->name_count) return;
    fprintf(f, "Named words in RAM:");
    for (int i = 0; i < opt->name_count; i++) {
        uint16_t w = mem_read_word(&m->mem, opt->names[i].addr);
        uint8_t lo = (uint8_t)w, hi = (uint8_t)(w >> 8);
        if (lo >= 0x21 && lo <= 0x7E && hi >= 0x21 && hi <= 0x7E)
            fprintf(f, "%s %s = \"%c%c\"", i ? "," : "", opt->names[i].label, lo, hi);
        else
            fprintf(f, "%s %s = %u", i ? "," : "", opt->names[i].label, w);
    }
    fputc('\n', f);
}

/* RAM block: data windows, active stack, and the loaded program */
static void print_ram_block(FILE *f, const Machine *m, const Memory *prev,
                            const ViewOptions *opt) {
    RamView v = make_view(m, prev, opt);
    const char *in = "  ";
    fprintf(f, "%sRAM block%s\n", in, prev ? " (* = changed by this step)" : "");
    display_ram_header(f, in);
    if (opt->window_count == 0) {
        display_ram_rows(f, &v, DATA_SEG_BASE, 16, in);
    } else {
        for (int i = 0; i < opt->window_count; i++) {
            if (i) fprintf(f, "%s  ...\n", in);
            display_ram_rows(f, &v, opt->windows[i].base, opt->windows[i].length, in);
        }
    }
    if (m->cpu.stack_low_water < STACK_INIT_SP) {
        fprintf(f, "%s  ...\n", in);
        display_ram_rows(f, &v, m->cpu.stack_low_water,
                         STACK_INIT_SP - m->cpu.stack_low_water, in);
    }
    fprintf(f, "%s  ...\n", in);
    uint32_t code = m->size < CODE_ROWS_MAX ? m->size : CODE_ROWS_MAX;
    display_ram_rows(f, &v, CODE_SEG_BASE, code, in);
    if (code < m->size)
        fprintf(f, "%s  ... %u more Code bytes not shown\n", in, m->size - code);
}

static void print_disassembly_at(char *out, size_t size, const Memory *mem, uint16_t addr) {
    isa_disassemble(mem_read_word(mem, addr), mem_read_word(mem, (uint16_t)(addr + 2)),
                    out, size);
}

static int finish(FILE *f, const Machine *m) {
    if (m->cpu.fault) {
        char text[160];
        cpu_fault_message(&m->cpu, text, sizeof(text));
        fprintf(f, "STOPPED (CPU fault): %s\n", text);
        return 1;
    }
    return 0;
}

/* ============================================================
   isa: the instruction set table
   ============================================================ */
void view_isa(FILE *f) {
    fprintf(f, "EMU16 INSTRUCTION SET ARCHITECTURE\n%s\n\n", RULE);
    fprintf(f, "Instruction word (16 bits, stored little endian: low byte at the lower address)\n\n");
    fprintf(f, "   bit:  15 14 13 12 11 10 | 9  8 | 7  6 | 5  4  3  2  1  0\n");
    fprintf(f, "         opcode (6 bits)   | mode | dst  | src / imm (6 bits)\n\n");
    fprintf(f, "Extension word: a second 16-bit word follows only when mode = 10 (DIRECT).\n");
    fprintf(f, "It holds an address, a jump target, a device port, or a 16-bit constant.\n\n");

    fprintf(f, "Addressing modes (bits 9-8)\n");
    fprintf(f, "  Bits  Mode      Source operand\n");
    fprintf(f, "  ----  --------  -----------------------------------------------\n");
    fprintf(f, "  00    REG       register R[src]\n");
    fprintf(f, "  01    IMM       src as a signed 6-bit constant (-32..31)\n");
    fprintf(f, "  10    DIRECT    extension word (address, target, port, constant)\n");
    fprintf(f, "  11    INDIRECT  RAM[R[src]]  (address held in a register)\n\n");

    fprintf(f, "Register fields (dst bits 7-6, src bits 1-0): 00 = R0, 01 = R1, 10 = R2, 11 = R3\n\n");

    fprintf(f, "Opcodes\n");
    fprintf(f, "  Binary  Hex   Mnemonic  Syntax                  Flags changed  Operation\n");
    fprintf(f, "  ------  ----  --------  ----------------------  -------------  -----------------------------------\n");
    for (int i = 0; i < isa_count(); i++) {
        const IsaEntry *e = isa_entry(i);
        char bin[9];
        isa_format_bits8((uint8_t)e->opcode, bin);
        fprintf(f, "  %s  0x%02X  %-8s  %-22s  %-13s  %s\n", bin + 2, e->opcode, e->mnemonic,
                e->syntax, e->flags, e->operation);
    }

    fprintf(f, "\nExample encodings\n");
    fprintf(f, "  %-19s  %-21s  %-6s  %s\n", "Instruction", "opcode mode dst src", "Word",
            "Extension word");
    fprintf(f, "  -------------------  ---------------------  ------  --------------\n");
    for (int i = 0; i < isa_count(); i++) {
        const IsaEntry *e = isa_entry(i);
        uint16_t w = MAKE_INSTR(e->opcode, e->ex_mode, e->ex_dst, e->ex_src);
        char text[48], fields[20];
        isa_disassemble(w, e->ex_ext, text, sizeof(text));
        isa_format_fields(w, fields);
        if (isa_has_extension(w))
            fprintf(f, "  %-19s  %-21s  0x%04X  0x%04X\n", text, fields, w, e->ex_ext);
        else
            fprintf(f, "  %-19s  %-21s  0x%04X  -\n", text, fields, w);
    }

    fprintf(f, "\nFlags changed: the FLAGS bits an instruction writes. \"Z N C, V=0\" means Z, N\n"
               "and C are set from the result and V is cleared; \"unchanged\" means FLAGS keep\n"
               "their old value (branches read FLAGS but do not change them).\n");
    fprintf(f, "\nFLAGS register (set by ALU instructions only)\n");
    fprintf(f, "  Bit  Flag  Set when\n");
    fprintf(f, "  ---  ----  ---------------------------------------------------------\n");
    fprintf(f, "  0    Z     result is 0\n");
    fprintf(f, "  1    N     bit 15 of the result is 1 (negative as a signed number)\n");
    fprintf(f, "  2    C     carry out of ADD/INC, borrow in SUB/DEC/CMP, MUL overflow,\n");
    fprintf(f, "             or the last bit shifted out by SHL/SHR\n");
    fprintf(f, "  3    V     signed overflow in ADD/INC/SUB/DEC/CMP\n");
}

/* ============================================================
   run: execute to completion and print the final state
   ============================================================ */
int view_run(const ViewOptions *opt) {
    Machine *m = machine_open(opt, 0, NULL);
    if (!m) return 1;
    printf("emu16: loaded %u bytes at 0x%04X from %s\n", m->size, CODE_SEG_BASE, opt->path);
    cpu_run(&m->cpu);
    if (m->mem.output_len && m->mem.output[m->mem.output_len - 1] != '\n') putchar('\n');
    printf("emu16: %s after %llu instructions (%llu clock ticks)\n\n",
           m->cpu.fault ? "stopped" : "halted",
           (unsigned long long)m->cpu.instruction_count,
           (unsigned long long)m->cpu.clock_ticks);
    display_cpu(stdout, &m->cpu, NULL, "  ");
    printf("\n");
    print_ram_block(stdout, m, NULL, opt);
    printf("\n");
    print_named_words(stdout, m, opt);
    int rc = finish(stdout, m);
    free(m);
    return rc;
}

/* ============================================================
   step: show every clock tick and the state after every
   instruction
   ============================================================ */
static void print_legend(FILE *f) {
    fprintf(f, "How to read each step\n");
    fprintf(f, "  clock N  PHASE  one clock tick; every instruction takes FETCH, DECODE, EXECUTE\n");
    fprintf(f, "  SPR             special-purpose registers: PC SP IR MAR MDR FLAGS\n");
    fprintf(f, "  GPR             general-purpose registers R0-R3 in hex, binary, and decimal\n");
    fprintf(f, "  ALU             operation, inputs A and B, result, and flags of this instruction\n");
    fprintf(f, "  RAM block       one 16-bit word per row: bytes in hex, binary, and ASCII\n");
    fprintf(f, "                  ('.' = not printable); Word is little endian (low byte first)\n");
    fprintf(f, "  *               value changed by this step\n");
}

int view_step(const ViewOptions *opt) {
    Machine *m = machine_open(opt, 1, NULL);
    if (!m) return 1;
    Memory *prev_mem = malloc(sizeof(Memory));
    CPU    *prev_cpu = malloc(sizeof(CPU));
    CPU    *tick_cpu = malloc(sizeof(CPU));
    if (!prev_mem || !prev_cpu || !tick_cpu) {
        fprintf(stderr, "emu16: out of memory\n");
        free(prev_mem); free(prev_cpu); free(tick_cpu); free(m);
        return 1;
    }
    FILE *f = stdout;

    fprintf(f, "%s\nEMU16 STEP-BY-STEP EXECUTION: %s\n%s\n\n", RULE, opt->path, RULE);
    fprintf(f, "PROGRAM LOADED INTO RAM: %u bytes copied to the Code segment at 0x%04X\n\n",
            m->size, CODE_SEG_BASE);
    display_load_listing(f, &m->mem, m->size, m->kinds, "  ");
    fprintf(f, "\n");
    print_legend(f);

    fprintf(f, "\n%s\nSTEP 0   state after loading, before the first clock tick\n%s\n", LINE, LINE);
    display_cpu(f, &m->cpu, NULL, "  ");
    fprintf(f, "\n");
    print_ram_block(f, m, NULL, opt);

    int step = 0;
    while (!m->cpu.halted) {
        char text[48];
        *prev_mem = m->mem;
        *prev_cpu = m->cpu;
        step++;
        print_disassembly_at(text, sizeof(text), &m->mem, m->cpu.pc);
        fprintf(f, "\n%s\nSTEP %d   instruction at 0x%04X: %s\n%s\n", LINE, step,
                m->cpu.pc, text, LINE);

        do {
            *tick_cpu = m->cpu;
            uint64_t ticks = m->cpu.clock_ticks;
            cpu_tick(&m->cpu);
            if (m->cpu.clock_ticks == ticks) break;          /* limit reached */
            display_tick(f, tick_cpu, &m->cpu);
            if (opt->every_tick && m->cpu.next_phase != PHASE_FETCH && !m->cpu.halted) {
                display_cpu(f, &m->cpu, tick_cpu, "                      ");
            }
        } while (m->cpu.next_phase != PHASE_FETCH && !m->cpu.halted);

        fprintf(f, "\n  CPU after step %d (clock tick %llu)\n", step,
                (unsigned long long)m->cpu.clock_ticks);
        display_cpu(f, &m->cpu, prev_cpu, "  ");
        fprintf(f, "\n");
        print_ram_block(f, m, prev_mem, opt);

        if (opt->interactive && !m->cpu.halted) {
            char line[16];
            fprintf(stderr, "[Enter] next instruction, [q] quit > ");
            if (!fgets(line, sizeof(line), stdin) || line[0] == 'q') break;
        }
    }

    fprintf(f, "\n%s\n", RULE);
    if (m->cpu.halted && !m->cpu.fault)
        fprintf(f, "RESULT: halted normally after %llu instructions (%llu clock ticks)\n",
                (unsigned long long)m->cpu.instruction_count,
                (unsigned long long)m->cpu.clock_ticks);
    print_named_words(f, m, opt);
    if (m->mem.output_len) fprintf(f, "Program output (STDOUT 0xF002): \"%s\"\n", m->mem.output);
    int rc = finish(f, m);
    if (!m->cpu.halted) { fprintf(f, "Stopped by the user.\n"); rc = 0; }
    fprintf(f, "%s\n", RULE);

    free(prev_mem); free(prev_cpu); free(tick_cpu); free(m);
    return rc;
}

/* ============================================================
   layout: the four segments at load, at each CALL, and at end
   ============================================================ */
#define LAYOUT_DATA_BYTES 16
#define LAYOUT_HEAP_BYTES 8

static int call_depth(const CPU *cpu) {
    int depth = 0;
    for (uint32_t a = cpu->sp; a < STACK_INIT_SP; a += 2)
        if (cpu_stack_tag(cpu, (uint16_t)a) == STACK_TAG_RETURN) depth++;
    return depth;
}

static void rest_of_segment(FILE *f, const Memory *mem, uint32_t from, uint32_t end,
                            const char *what) {
    uint32_t nonzero = 0;
    for (uint32_t a = from; a <= end; a++) nonzero += mem->data[a] != 0;
    if (nonzero)
        fprintf(f, "             (rest of %s 0x%04X-0x%04X: %u nonzero bytes not shown)\n",
                what, from, end, nonzero);
    else
        fprintf(f, "             (rest of %s 0x%04X-0x%04X: all zero)\n", what, from, end);
}

static void print_snapshot(FILE *f, const Machine *m, const Memory *prev,
                           const ViewOptions *opt, uint16_t stack_from,
                           int number, int total, const char *title) {
    const CPU *c = &m->cpu;
    RamView v = make_view(m, prev, opt);
    v.frame_args      = frame_args;
    v.frame_arg_count = opt->call_args;
    v.call_name       = opt->call_name;
    fprintf(f, "\n%s\nSNAPSHOT %d of %d   %s\n%s\n", LINE, number, total, title, LINE);
    fprintf(f, "  PC=0x%04X  SP=0x%04X  R0=%u  R1=%u  R2=%u  R3=%u   call depth %d   "
               "instructions executed %llu\n",
            c->pc, c->sp, c->registers[0], c->registers[1], c->registers[2],
            c->registers[3], call_depth(c), (unsigned long long)c->instruction_count);
    if (prev) fprintf(f, "  (* = changed since the previous snapshot)\n");
    fprintf(f, "\n");
    display_ram_header(f, "  ");

    fprintf(f, "  DATA   0x%04X-0x%04X  global variables\n", DATA_SEG_BASE, DATA_SEG_END);
    display_ram_rows(f, &v, DATA_SEG_BASE, LAYOUT_DATA_BYTES, "  ");
    rest_of_segment(f, &m->mem, DATA_SEG_BASE + LAYOUT_DATA_BYTES, DATA_SEG_END, "Data");

    fprintf(f, "  HEAP   0x%04X-0x%04X  dynamic memory (this program does not allocate any)\n",
            HEAP_SEG_BASE, HEAP_SEG_END);
    display_ram_rows(f, &v, HEAP_SEG_BASE, LAYOUT_HEAP_BYTES, "  ");
    rest_of_segment(f, &m->mem, HEAP_SEG_BASE + LAYOUT_HEAP_BYTES, HEAP_SEG_END, "Heap");

    fprintf(f, "  STACK  0x%04X-0x%04X  grows from 0x2000 toward 0x1000; ", STACK_SEG_BASE, STACK_SEG_END);
    if (c->sp == STACK_INIT_SP) fprintf(f, "empty (SP = 0x2000)\n");
    else fprintf(f, "in use 0x%04X-0x%04X (%u bytes)\n", c->sp, STACK_SEG_END,
                 STACK_INIT_SP - c->sp);
    if (stack_from < STACK_INIT_SP)
        display_ram_rows(f, &v, stack_from, STACK_INIT_SP - stack_from, "  ");
    rest_of_segment(f, &m->mem, STACK_SEG_BASE, (uint32_t)stack_from - 1, "Stack");

    fprintf(f, "  CODE   0x%04X-0x%04X  the executable (%u bytes)\n", CODE_SEG_BASE,
            CODE_SEG_END, m->size);
    display_ram_rows(f, &v, CODE_SEG_BASE, m->size, "  ");
    rest_of_segment(f, &m->mem, CODE_SEG_BASE + m->size, CODE_SEG_END, "Code");
}

static void print_segment_map(FILE *f, const Machine *m, const ViewOptions *opt) {
    fprintf(f, "  Address   +----------------------+\n");
    fprintf(f, "  0x0000    | DATA         2 KiB   |  global variables");
    for (int i = 0; i < opt->name_count; i++)
        fprintf(f, "%s %s @ 0x%04X", i ? "," : ":", opt->names[i].label, opt->names[i].addr);
    fprintf(f, "\n  0x07FF    +----------------------+\n");
    fprintf(f, "  0x0800    | HEAP         2 KiB   |  dynamic memory (unused here: no malloc)\n");
    fprintf(f, "  0x0FFF    +----------------------+\n");
    fprintf(f, "  0x1000    | STACK        4 KiB   |  return addresses and saved registers\n");
    fprintf(f, "            |   ^ grows upward     |  toward lower addresses; SP = 0x2000 when empty\n");
    fprintf(f, "  0x1FFF    +----------------------+\n");
    fprintf(f, "  0x2000    | CODE        52 KiB   |  executable: %u bytes at 0x2000-0x%04X\n",
            m->size, CODE_SEG_BASE + m->size - 1);
    fprintf(f, "            |                      |  PC = 0x2000 at start\n");
    fprintf(f, "  0xEFFF    +----------------------+\n");
    fprintf(f, "  0xF000-0xF0FF memory-mapped devices (not a program segment)\n");
}

int view_layout(const ViewOptions *opt) {
    uint8_t *program = NULL;
    Machine *m = machine_open(opt, 1, &program);
    if (!m) return 1;
    Memory *prev = malloc(sizeof(Memory));
    if (!prev) { free(program); free(m); return 1; }
    FILE *f = stdout;

    /* Dry run: find how deep the stack and the calls go */
    int calls = 0, max_depth = 0;
    while (!m->cpu.halted) {
        cpu_step(&m->cpu);
        if (!m->cpu.fault && m->cpu.decoded.opcode == OP_CALL) calls++;
        int d = call_depth(&m->cpu);
        if (d > max_depth) max_depth = d;
    }
    if (m->cpu.fault) {
        finish(stderr, m);
        free(prev); free(program); free(m);
        return 1;
    }
    uint16_t stack_from = m->cpu.stack_low_water;
    machine_reset(m, program, m->size, opt->max_instructions, 1);
    memset(frame_args, 0, sizeof(frame_args));
    int total = calls + 2;

    fprintf(f, "%s\nEMU16 PROGRAM LAYOUT: %s\n%s\n\n", RULE, opt->path, RULE);
    fprintf(f, "1. EXECUTABLE LOADED INTO MEMORY\n");
    fprintf(f, "   %u bytes of machine code copied to 0x%04X. Each row is one 16-bit word as it\n"
               "   sits in RAM, decoded back into Emu16 assembly.\n\n", m->size, CODE_SEG_BASE);
    display_load_listing(f, &m->mem, m->size, m->kinds, "  ");

    fprintf(f, "\n2. THE FOUR PROGRAM SEGMENTS\n\n");
    print_segment_map(f, m, opt);

    fprintf(f, "\n3. MEMORY CONTENTS: at load, after every CALL, and at the end\n");
    fprintf(f, "   RAM rows: bytes in hex, binary, and ASCII ('.' = not printable);\n"
               "   Word is little endian. Meaning shows instructions, stack contents, and names.\n");

    int number = 1, call = 0;
    print_snapshot(f, m, NULL, opt, stack_from, number++, total,
                   "after loading, before the first instruction");
    *prev = m->mem;

    while (!m->cpu.halted) {
        uint16_t at = m->cpu.pc;
        cpu_step(&m->cpu);
        if (m->cpu.decoded.opcode == OP_CALL && !m->cpu.fault) {
            char title[160];
            call++;
            char text[64];
            memcpy(&frame_args[(m->cpu.sp - STACK_SEG_BASE) / 2 * 4], m->cpu.registers,
                   sizeof(m->cpu.registers));
            display_call_text(text, sizeof(text), opt->call_name ? opt->call_name : "call",
                              m->cpu.registers, opt->call_args);
            snprintf(title, sizeof(title), "after CALL #%d at 0x%04X: %s starts, depth %d",
                     call, at, text, call_depth(&m->cpu));
            print_snapshot(f, m, prev, opt, stack_from, number++, total, title);
            *prev = m->mem;
        }
    }
    print_snapshot(f, m, prev, opt, stack_from, number, total, "program end (after HALT)");

    fprintf(f, "\n%s\nSUMMARY\n", RULE);
    fprintf(f, "  CALL instructions executed: %d\n", calls);
    fprintf(f, "  deepest call depth: %d\n", max_depth);
    fprintf(f, "  lowest SP: 0x%04X (%u bytes of stack used at most)\n",
            stack_from, STACK_INIT_SP - stack_from);
    fprintf(f, "  instructions executed: %llu (%llu clock ticks)\n",
            (unsigned long long)m->cpu.instruction_count,
            (unsigned long long)m->cpu.clock_ticks);
    fprintf(f, "  final SP = 0x%04X (%s)\n", m->cpu.sp,
            m->cpu.sp == STACK_INIT_SP ? "stack empty again" : "stack not empty");
    fprintf(f, "  ");
    print_named_words(f, m, opt);
    if (!opt->name_count) fprintf(f, "R0 = %u\n", m->cpu.registers[0]);
    fprintf(f, "%s\n", RULE);

    int rc = finish(f, m);
    free(prev); free(program); free(m);
    return rc;
}
