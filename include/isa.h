#ifndef ISA_H
#define ISA_H

#include <stdint.h>

/* ============================================================
   Sim16 instruction set architecture: encoding and memory map.

   Instruction word (16 bits, stored little endian):

     15        10  9    8  7   6  5           0
    +------------+--------+------+-------------+
    |   OPCODE   |  MODE  | DST  |  SRC / IMM  |
    |   6 bits   | 2 bits |2 bits|   6 bits    |
    +------------+--------+------+-------------+

   MODE = 10 (DIRECT) means one 16-bit extension word follows the
   instruction word. It holds an address, a port, or a 16-bit
   immediate. Every other mode is a single word.

   The per-instruction table (mnemonic, operands, allowed modes)
   lives in isa_table.h / isa_table.c.
   ============================================================ */

/* Addressing modes (bits 9..8) */
typedef enum {
    MODE_REG      = 0x0,   /* 00: operand is register SRC[1:0]          */
    MODE_IMM      = 0x1,   /* 01: operand is SRC, a signed 6-bit value   */
    MODE_DIRECT   = 0x2,   /* 10: extension word follows the instruction */
    MODE_INDIRECT = 0x3    /* 11: operand is memory at address in Rsrc   */
} AddressMode;

/* General-purpose registers (2-bit field) */
typedef enum {
    REG_R0 = 0x0,   /* argument and return value */
    REG_R1 = 0x1,   /* scratch                   */
    REG_R2 = 0x2,   /* scratch                   */
    REG_R3 = 0x3    /* scratch / pointer         */
} Register;

#define NUM_GP_REGS  4

/* FLAGS register bits */
#define FLAG_Z  (1 << 0)   /* Zero: result was 0                 */
#define FLAG_N  (1 << 1)   /* Negative: bit 15 of result is 1    */
#define FLAG_C  (1 << 2)   /* Carry: unsigned overflow or borrow */
#define FLAG_V  (1 << 3)   /* Overflow: signed overflow          */

/* Opcodes (bits 15..10) */
typedef enum {
    OP_NOP   = 0x00,
    OP_HALT  = 0x01,
    OP_MOV   = 0x02,
    OP_LOAD  = 0x03,
    OP_STORE = 0x04,
    OP_PUSH  = 0x05,
    OP_POP   = 0x06,
    OP_ADD   = 0x07,
    OP_SUB   = 0x08,
    OP_MUL   = 0x09,
    OP_INC   = 0x0A,
    OP_DEC   = 0x0B,
    OP_AND   = 0x0C,
    OP_OR    = 0x0D,
    OP_XOR   = 0x0E,
    OP_NOT   = 0x0F,
    OP_SHL   = 0x10,
    OP_SHR   = 0x11,
    OP_CMP   = 0x12,
    OP_JMP   = 0x13,
    OP_JZ    = 0x14,
    OP_JNZ   = 0x15,
    OP_JL    = 0x16,
    OP_JGE   = 0x17,
    OP_JC    = 0x18,
    OP_CALL  = 0x19,
    OP_RET   = 0x1A,
    OP_IN    = 0x1B,
    OP_OUT   = 0x1C,
    OP_LOADB = 0x1D,
    OP_MOVW  = 0x1E
} Opcode;

#define NUM_OPCODES  0x1F

/* Build and split instruction words */
#define MAKE_INSTR(op, mode, dst, src) \
    ((uint16_t)(((op) << 10) | ((mode) << 8) | ((dst) << 6) | ((src) & 0x3F)))

#define INSTR_OPCODE(i)  (((i) >> 10) & 0x3F)
#define INSTR_MODE(i)    (((i) >>  8) & 0x03)
#define INSTR_DST(i)     (((i) >>  6) & 0x03)
#define INSTR_SRC(i)     ((i)         & 0x3F)
#define INSTR_SRC_REG(i) ((i)         & 0x03)

/* Sign-extend the 6-bit immediate field */
#define SIGN_EXT6(v)  ((int16_t)(((v) & 0x20) ? ((v) | 0xFFC0) : (v)))

/* Largest shift amount accepted by SHL/SHR */
#define MAX_SHIFT     15

/* Instruction sizes in bytes */
#define INSTR_SIZE        2u   /* instruction word only            */
#define INSTR_SIZE_DIRECT 4u   /* instruction word + extension word */

/* ------------------------------------------------------------
   Memory map (64 KiB). Four program segments plus device I/O.
   ------------------------------------------------------------ */
#define MEM_SIZE          0x10000u

#define DATA_SEG_BASE     0x0000u   /* global variables            */
#define DATA_SEG_SIZE     0x0800u   /* 2 KiB                       */
#define DATA_SEG_END      (DATA_SEG_BASE + DATA_SEG_SIZE - 1)

#define HEAP_SEG_BASE     0x0800u   /* dynamic data (unused by examples) */
#define HEAP_SEG_SIZE     0x0800u   /* 2 KiB                       */
#define HEAP_SEG_END      (HEAP_SEG_BASE + HEAP_SEG_SIZE - 1)

#define STACK_SEG_BASE    0x1000u   /* stack grows downward        */
#define STACK_SEG_SIZE    0x1000u   /* 4 KiB                       */
#define STACK_SEG_END     (STACK_SEG_BASE + STACK_SEG_SIZE - 1)

/* SP points at the most recently pushed word. An empty stack has
   SP = 0x2000, one past the top, so the first PUSH writes the
   aligned word 0x1FFE-0x1FFF. */
#define STACK_INIT_SP     (STACK_SEG_END + 1u)

#define CODE_SEG_BASE     0x2000u   /* programs load here; PC starts here */
#define CODE_SEG_SIZE     0xD000u   /* 52 KiB                      */
#define CODE_SEG_END      (CODE_SEG_BASE + CODE_SEG_SIZE - 1)

#define MMIO_BASE         0xF000u   /* memory-mapped devices       */
#define MMIO_SIZE         0x0100u
#define MMIO_END          (MMIO_BASE + MMIO_SIZE - 1)

#define MMIO_TIMER_COUNT  0xF000u   /* read: timer ticks           */
#define MMIO_TIMER_CTRL   0xF001u   /* write: 1 = start, 0 = stop  */
#define MMIO_STDOUT       0xF002u   /* write: print one character  */
#define MMIO_STDIN        0xF003u   /* read: one input character   */

/* ------------------------------------------------------------
   Calling convention used by the examples
     R0      argument on entry, return value on exit
     R1-R3   scratch; a callee saves what it needs with PUSH/POP
     CALL    pushes the return address, then jumps
     RET     pops the return address into PC
   ------------------------------------------------------------ */

#endif /* ISA_H */
