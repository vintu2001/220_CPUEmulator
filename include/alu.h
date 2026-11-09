#ifndef ALU_H
#define ALU_H

#include <stdint.h>

/* ============================================================
   Arithmetic logic unit.

   The ALU is combinational: given an operation and two 16-bit
   inputs A and B it produces a 16-bit result and the four flags
   Z N C V. It holds no state; the CPU keeps the last operation in
   its ALU latch (cpu.h) so it can be displayed.
   ============================================================ */

typedef enum {
    ALU_ADD, ALU_SUB, ALU_MUL, ALU_INC, ALU_DEC,
    ALU_AND, ALU_OR,  ALU_XOR, ALU_NOT,
    ALU_SHL, ALU_SHR, ALU_CMP
} AluOp;

typedef struct {
    uint16_t result;
    uint8_t  flags;     /* FLAG_Z | FLAG_N | FLAG_C | FLAG_V (isa.h) */
} ALUResult;

/* Flag rules
     Z  result == 0
     N  bit 15 of result
     C  ADD/INC: carry out of bit 15
        SUB/DEC/CMP: borrow (A < B unsigned)
        MUL: product does not fit in 16 bits
        SHL/SHR: last bit shifted out
        logic ops: 0
     V  ADD/INC/SUB/DEC/CMP: signed overflow; otherwise 0
   INC and DEC use B = 1. NOT ignores B. SHL/SHR shift by B (0..15). */
ALUResult   alu_compute(AluOp op, uint16_t a, uint16_t b);

const char *alu_op_name(AluOp op);

#endif /* ALU_H */
