#ifndef CPU_H
#define CPU_H

#include <stddef.h>
#include <stdint.h>
#include "alu.h"
#include "bus.h"
#include "isa.h"

/* ============================================================
   Sim16 CPU.

   The CPU is driven by a clock. Each call to cpu_tick() is one
   clock tick and performs one phase of the instruction cycle:

     FETCH    MAR <- PC; MDR <- RAM[MAR] over the bus; IR <- MDR;
              PC <- PC + 2
     DECODE   split IR into opcode, mode, dst, src; check them
              against the ISA table; if MODE = DIRECT read the
              extension word over the bus and PC <- PC + 2
     EXECUTE  run the ALU, move data, access memory, or branch

   So every instruction takes three ticks. cpu_step() runs one
   whole instruction (FETCH, DECODE, EXECUTE).
   ============================================================ */

typedef enum { PHASE_FETCH, PHASE_DECODE, PHASE_EXECUTE } CpuPhase;

typedef enum {
    FAULT_NONE,
    FAULT_BAD_OPCODE,        /* opcode not in the ISA table        */
    FAULT_BAD_MODE,          /* mode not allowed for the opcode    */
    FAULT_BAD_SHIFT,         /* shift amount outside 0..15          */
    FAULT_BAD_PORT,          /* IN/OUT address outside MMIO window  */
    FAULT_STACK_OVERFLOW,    /* PUSH/CALL below 0x1000              */
    FAULT_STACK_UNDERFLOW,   /* POP/RET with an empty stack         */
    FAULT_INSTRUCTION_LIMIT  /* ran longer than max_instructions    */
} CpuFault;

/* Fields produced by the DECODE phase */
typedef struct {
    uint8_t  opcode, mode, dst, src;
    uint8_t  has_ext;        /* 1 if an extension word was read    */
    uint16_t ext;            /* address, port, or 16-bit immediate */
} Decoded;

/* The ALU latch: inputs and outputs of the last ALU operation in
   the current instruction. `active` is 0 when the instruction did
   not use the ALU (MOV, LOAD, JMP, ...). */
typedef struct {
    uint8_t  active;
    AluOp    op;
    uint16_t a, b, result;
    uint8_t  flags;
} ALUState;

/* What each word on the stack holds, for the Program Layout view */
typedef enum {
    STACK_TAG_NONE,
    STACK_TAG_RETURN,        /* pushed by CALL      */
    STACK_TAG_SAVED_R0,      /* pushed by PUSH R0.. */
    STACK_TAG_SAVED_R1,
    STACK_TAG_SAVED_R2,
    STACK_TAG_SAVED_R3
} StackTag;

#define STACK_WORDS (STACK_SEG_SIZE / 2)
#define CPU_DEFAULT_MAX_INSTRUCTIONS 100000u

typedef struct {
    /* General-purpose registers */
    uint16_t registers[NUM_GP_REGS];

    /* Special-purpose registers */
    uint16_t pc;             /* address of the next word to fetch   */
    uint16_t sp;             /* address of the top word on the stack */
    uint16_t ir;             /* instruction register                 */
    uint16_t mar;            /* memory address register              */
    uint16_t mdr;            /* memory data register                 */
    uint8_t  flags;          /* Z N C V                              */

    ALUState alu;
    Decoded  decoded;

    /* Clock and control */
    CpuPhase next_phase;     /* phase the next tick will run         */
    CpuPhase last_phase;     /* phase the last tick ran              */
    uint16_t instr_addr;     /* address of the current instruction   */
    uint64_t clock_ticks;
    uint64_t instruction_count;
    uint64_t max_instructions;   /* 0 = no limit                     */
    uint8_t  halted;
    CpuFault fault;

    /* Stack bookkeeping for displays */
    uint16_t stack_low_water;    /* lowest SP reached                */
    uint8_t  stack_tags[STACK_WORDS];

    Bus     *bus;
} CPU;

void cpu_init(CPU *cpu, Bus *bus);

/* Copy a program into the Code segment at 0x2000.
   Returns 0, or -1 if it does not fit. */
int  cpu_load(CPU *cpu, const uint8_t *program, uint32_t size);

/* One clock tick (one phase). Returns 1 once the CPU has halted. */
int  cpu_tick(CPU *cpu);

/* One whole instruction (ticks until the next FETCH).
   Returns 1 once the CPU has halted. */
int  cpu_step(CPU *cpu);

/* Run until HALT or a fault. Returns the instruction count. */
uint64_t cpu_run(CPU *cpu);

/* Stack helpers (also used by tests) */
void     cpu_push(CPU *cpu, uint16_t value, StackTag tag);
uint16_t cpu_pop(CPU *cpu);
StackTag cpu_stack_tag(const CPU *cpu, uint16_t addr);

const char *cpu_phase_name(CpuPhase phase);
const char *cpu_fault_name(CpuFault fault);

/* Full fault message naming the instruction that faulted, e.g.
   "0x2002 SHL R0, #20: shift amount outside 0..15". Writes "no fault"
   when cpu->fault is FAULT_NONE. */
void cpu_fault_message(const CPU *cpu, char *out, size_t size);

#endif /* CPU_H */
