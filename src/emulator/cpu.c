#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "isa_table.h"

/* ============================================================
   Lifecycle
   ============================================================ */
void cpu_init(CPU *cpu, Bus *bus) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->bus              = bus;
    cpu->pc               = CODE_SEG_BASE;
    cpu->sp               = STACK_INIT_SP;
    cpu->stack_low_water  = STACK_INIT_SP;
    cpu->next_phase       = PHASE_FETCH;
    cpu->last_phase       = PHASE_EXECUTE;
    cpu->max_instructions = CPU_DEFAULT_MAX_INSTRUCTIONS;
}

int cpu_load(CPU *cpu, const uint8_t *program, uint32_t size) {
    if (size > CODE_SEG_SIZE) return -1;
    memcpy(&cpu->bus->memory->data[CODE_SEG_BASE], program, size);
    return 0;
}

static void raise_fault(CPU *cpu, CpuFault fault) {
    cpu->fault  = fault;
    cpu->halted = 1;
}

/* ============================================================
   Memory access. Every access goes over the bus; the CPU side of
   the bus is the MAR (address) and MDR (data) register pair.
   ============================================================ */
static uint16_t read_word(CPU *cpu, uint16_t addr) {
    cpu->mar = addr;
    cpu->mdr = bus_read_word(cpu->bus, addr);
    return cpu->mdr;
}

static uint8_t read_byte(CPU *cpu, uint16_t addr) {
    cpu->mar = addr;
    cpu->mdr = bus_read_byte(cpu->bus, addr);
    return (uint8_t)cpu->mdr;
}

static void write_word(CPU *cpu, uint16_t addr, uint16_t value) {
    cpu->mar = addr;
    cpu->mdr = value;
    bus_write_word(cpu->bus, addr, value);
}

/* ============================================================
   Stack: grows downward. SP points at the top (last pushed)
   word; an empty stack has SP = 0x2000.
   ============================================================ */
static int stack_index(uint16_t addr) {
    if (addr < STACK_SEG_BASE || addr > STACK_SEG_END) return -1;
    return (addr - STACK_SEG_BASE) / 2;
}

void cpu_push(CPU *cpu, uint16_t value, StackTag tag) {
    if (cpu->sp < STACK_SEG_BASE + 2u) {
        raise_fault(cpu, FAULT_STACK_OVERFLOW);
        return;
    }
    cpu->sp -= 2;
    write_word(cpu, cpu->sp, value);
    int i = stack_index(cpu->sp);
    if (i >= 0) cpu->stack_tags[i] = (uint8_t)tag;
    if (cpu->sp < cpu->stack_low_water) cpu->stack_low_water = cpu->sp;
}

uint16_t cpu_pop(CPU *cpu) {
    if (cpu->sp >= STACK_INIT_SP) {
        raise_fault(cpu, FAULT_STACK_UNDERFLOW);
        return 0;
    }
    uint16_t value = read_word(cpu, cpu->sp);
    cpu->sp += 2;
    return value;
}

StackTag cpu_stack_tag(const CPU *cpu, uint16_t addr) {
    int i = stack_index(addr);
    return i < 0 ? STACK_TAG_NONE : (StackTag)cpu->stack_tags[i];
}

/* ============================================================
   Phase 1: FETCH
   ============================================================ */
static void fetch(CPU *cpu) {
    cpu->alu.active = 0;
    cpu->instr_addr = cpu->pc;
    cpu->ir = read_word(cpu, cpu->pc);       /* MAR <- PC, MDR <- RAM */
    cpu->pc += INSTR_SIZE;
}

/* ============================================================
   Phase 2: DECODE
   ============================================================ */
static void decode(CPU *cpu) {
    Decoded *d = &cpu->decoded;
    d->opcode  = INSTR_OPCODE(cpu->ir);
    d->mode    = INSTR_MODE(cpu->ir);
    d->dst     = INSTR_DST(cpu->ir);
    d->src     = INSTR_SRC(cpu->ir);
    d->has_ext = 0;
    d->ext     = 0;

    const IsaEntry *entry = isa_lookup(d->opcode);
    if (!entry) { raise_fault(cpu, FAULT_BAD_OPCODE); return; }
    if (!(entry->modes & (1u << d->mode))) { raise_fault(cpu, FAULT_BAD_MODE); return; }

    if (d->mode == MODE_DIRECT) {            /* read the extension word */
        d->ext     = read_word(cpu, cpu->pc);
        d->has_ext = 1;
        cpu->pc   += INSTR_SIZE;
    }
}

/* ============================================================
   Phase 3: EXECUTE
   ============================================================ */

/* Value of the source operand for the decoded addressing mode */
static uint16_t source_operand(CPU *cpu, const Decoded *d) {
    switch (d->mode) {
        case MODE_REG:    return cpu->registers[d->src & 3];
        case MODE_IMM:    return (uint16_t)SIGN_EXT6(d->src);
        case MODE_DIRECT: return read_word(cpu, d->ext);
        default:          return read_word(cpu, cpu->registers[d->src & 3]);
    }
}

/* Drive the ALU, latch its inputs and outputs, update FLAGS */
static void use_alu(CPU *cpu, AluOp op, uint16_t a, uint16_t b,
                    int write_back) {
    ALUResult r = alu_compute(op, a, b);
    cpu->alu.active = 1;
    cpu->alu.op     = op;
    cpu->alu.a      = a;
    cpu->alu.b      = b;
    cpu->alu.result = r.result;
    cpu->alu.flags  = r.flags;
    cpu->flags      = r.flags;
    if (write_back) cpu->registers[cpu->decoded.dst] = r.result;
}

static int branch_taken(const CPU *cpu, uint8_t opcode) {
    int z = !!(cpu->flags & FLAG_Z), n = !!(cpu->flags & FLAG_N);
    int c = !!(cpu->flags & FLAG_C), v = !!(cpu->flags & FLAG_V);
    switch (opcode) {
        case OP_JMP: return 1;
        case OP_JZ:  return z;
        case OP_JNZ: return !z;
        case OP_JL:  return n != v;
        case OP_JGE: return n == v;
        case OP_JC:  return c;
        default:     return 0;
    }
}

static void execute(CPU *cpu) {
    const Decoded *d = &cpu->decoded;
    uint16_t *rd = &cpu->registers[d->dst];

    switch ((Opcode)d->opcode) {
        case OP_NOP:  break;
        case OP_HALT: cpu->halted = 1; break;

        case OP_MOV:
        case OP_LOAD:
            *rd = source_operand(cpu, d);
            break;

        case OP_STORE: {
            uint16_t addr = d->mode == MODE_DIRECT ? d->ext
                                                   : cpu->registers[d->src & 3];
            write_word(cpu, addr, *rd);
            break;
        }

        case OP_LOADB:
            *rd = read_byte(cpu, cpu->registers[d->src & 3]);
            break;

        case OP_MOVW:
            *rd = d->ext;
            break;

        case OP_PUSH:
            cpu_push(cpu, *rd, (StackTag)(STACK_TAG_SAVED_R0 + d->dst));
            break;

        case OP_POP: {
            uint16_t value = cpu_pop(cpu);
            if (!cpu->fault) *rd = value;
            break;
        }

        /* ALU instructions: A = Rd, B = source operand */
        case OP_ADD: use_alu(cpu, ALU_ADD, *rd, source_operand(cpu, d), 1); break;
        case OP_SUB: use_alu(cpu, ALU_SUB, *rd, source_operand(cpu, d), 1); break;
        case OP_MUL: use_alu(cpu, ALU_MUL, *rd, source_operand(cpu, d), 1); break;
        case OP_AND: use_alu(cpu, ALU_AND, *rd, source_operand(cpu, d), 1); break;
        case OP_OR:  use_alu(cpu, ALU_OR,  *rd, source_operand(cpu, d), 1); break;
        case OP_XOR: use_alu(cpu, ALU_XOR, *rd, source_operand(cpu, d), 1); break;
        case OP_CMP: use_alu(cpu, ALU_CMP, *rd, source_operand(cpu, d), 0); break;
        case OP_INC: use_alu(cpu, ALU_INC, *rd, 1, 1); break;
        case OP_DEC: use_alu(cpu, ALU_DEC, *rd, 1, 1); break;
        case OP_NOT: use_alu(cpu, ALU_NOT, *rd, 0, 1); break;

        case OP_SHL:
        case OP_SHR: {
            int16_t amount = SIGN_EXT6(d->src);
            if (amount < 0 || amount > MAX_SHIFT) {
                raise_fault(cpu, FAULT_BAD_SHIFT);
                break;
            }
            use_alu(cpu, d->opcode == OP_SHL ? ALU_SHL : ALU_SHR,
                    *rd, (uint16_t)amount, 1);
            break;
        }

        case OP_JMP: case OP_JZ: case OP_JNZ:
        case OP_JL:  case OP_JGE: case OP_JC:
            if (branch_taken(cpu, d->opcode)) cpu->pc = d->ext;
            break;

        case OP_CALL:
            cpu_push(cpu, cpu->pc, STACK_TAG_RETURN);   /* return address */
            if (!cpu->fault) cpu->pc = d->ext;
            break;

        case OP_RET: {
            uint16_t target = cpu_pop(cpu);
            if (!cpu->fault) cpu->pc = target;
            break;
        }

        case OP_IN:
        case OP_OUT:
            if (!mem_is_mmio(d->ext)) { raise_fault(cpu, FAULT_BAD_PORT); break; }
            if (d->opcode == OP_IN) *rd = read_word(cpu, d->ext);
            else                    write_word(cpu, d->ext, *rd);
            break;
    }
}

/* ============================================================
   Clock
   ============================================================ */
int cpu_tick(CPU *cpu) {
    if (cpu->halted) return 1;

    if (cpu->next_phase == PHASE_FETCH && cpu->max_instructions &&
        cpu->instruction_count >= cpu->max_instructions) {
        raise_fault(cpu, FAULT_INSTRUCTION_LIMIT);
        return 1;
    }

    bus_clear_log(cpu->bus);
    cpu->last_phase = cpu->next_phase;

    switch (cpu->next_phase) {
        case PHASE_FETCH:
            /* The MMIO timer counts instructions */
            if (cpu->bus->memory->timer_running) cpu->bus->memory->timer_count++;
            fetch(cpu);
            cpu->next_phase = PHASE_DECODE;
            break;
        case PHASE_DECODE:
            decode(cpu);
            cpu->next_phase = PHASE_EXECUTE;
            break;
        case PHASE_EXECUTE:
            execute(cpu);
            cpu->instruction_count++;
            cpu->next_phase = PHASE_FETCH;
            break;
    }
    cpu->clock_ticks++;
    return cpu->halted;
}

int cpu_step(CPU *cpu) {
    do {
        if (cpu_tick(cpu)) return 1;
    } while (cpu->next_phase != PHASE_FETCH);
    return 0;
}

uint64_t cpu_run(CPU *cpu) {
    while (!cpu->halted) cpu_step(cpu);
    return cpu->instruction_count;
}

const char *cpu_phase_name(CpuPhase phase) {
    switch (phase) {
        case PHASE_FETCH:  return "FETCH";
        case PHASE_DECODE: return "DECODE";
        default:           return "EXECUTE";
    }
}

const char *cpu_fault_name(CpuFault fault) {
    switch (fault) {
        case FAULT_NONE:              return "none";
        case FAULT_BAD_OPCODE:        return "undefined opcode";
        case FAULT_BAD_MODE:          return "addressing mode not allowed for this instruction";
        case FAULT_BAD_SHIFT:         return "shift amount outside 0..15";
        case FAULT_BAD_PORT:          return "IN/OUT address outside the MMIO window 0xF000-0xF0FF";
        case FAULT_STACK_OVERFLOW:    return "stack overflow (SP would go below 0x1000)";
        case FAULT_STACK_UNDERFLOW:   return "stack underflow (POP or RET with an empty stack)";
        case FAULT_INSTRUCTION_LIMIT: return "instruction limit reached (program did not halt)";
    }
    return "unknown fault";
}

void cpu_fault_message(const CPU *cpu, char *out, size_t size) {
    const Decoded *d = &cpu->decoded;
    const IsaEntry *e = isa_lookup(d->opcode);
    char text[48];

    switch (cpu->fault) {
        case FAULT_NONE:
            snprintf(out, size, "no fault");
            return;
        case FAULT_INSTRUCTION_LIMIT:
            /* raised before fetching, so there is no faulting instruction */
            snprintf(out, size, "0x%04X, after %llu instructions: %s",
                     cpu->pc, (unsigned long long)cpu->instruction_count,
                     cpu_fault_name(cpu->fault));
            return;
        case FAULT_BAD_OPCODE:
            snprintf(out, size, "0x%04X word 0x%04X: opcode 0x%02X is undefined",
                     cpu->instr_addr, cpu->ir, d->opcode);
            return;
        case FAULT_BAD_MODE:
            snprintf(out, size, "0x%04X word 0x%04X: %s does not allow mode %s",
                     cpu->instr_addr, cpu->ir, e ? e->mnemonic : "?", isa_mode_name(d->mode));
            return;
        default:
            isa_disassemble(cpu->ir, d->ext, text, sizeof(text));
            snprintf(out, size, "0x%04X %s: %s", cpu->instr_addr, text,
                     cpu_fault_name(cpu->fault));
            return;
    }
}
