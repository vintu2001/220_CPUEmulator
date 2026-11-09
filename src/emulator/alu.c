#include "alu.h"
#include "isa.h"

static uint8_t zero_negative(uint16_t r) {
    uint8_t flags = 0;
    if (r == 0)      flags |= FLAG_Z;
    if (r & 0x8000)  flags |= FLAG_N;
    return flags;
}

static ALUResult add(uint16_t a, uint16_t b) {
    uint32_t full = (uint32_t)a + b;
    ALUResult r = { (uint16_t)full, 0 };
    r.flags = zero_negative(r.result);
    if (full > 0xFFFF) r.flags |= FLAG_C;
    /* signed overflow: operands have the same sign, result differs */
    if (!((a ^ b) & 0x8000) && ((a ^ r.result) & 0x8000)) r.flags |= FLAG_V;
    return r;
}

static ALUResult sub(uint16_t a, uint16_t b) {
    ALUResult r = { (uint16_t)(a - b), 0 };
    r.flags = zero_negative(r.result);
    if (a < b) r.flags |= FLAG_C;                       /* borrow */
    /* signed overflow: operands differ in sign, result sign != A */
    if (((a ^ b) & 0x8000) && ((a ^ r.result) & 0x8000)) r.flags |= FLAG_V;
    return r;
}

ALUResult alu_compute(AluOp op, uint16_t a, uint16_t b) {
    ALUResult r = { 0, 0 };
    switch (op) {
        case ALU_ADD: return add(a, b);
        case ALU_INC: return add(a, 1);
        case ALU_SUB:
        case ALU_CMP: return sub(a, b);
        case ALU_DEC: return sub(a, 1);
        case ALU_MUL: {
            uint32_t full = (uint32_t)a * b;
            r.result = (uint16_t)full;
            r.flags  = zero_negative(r.result);
            if (full > 0xFFFF) r.flags |= FLAG_C;
            return r;
        }
        case ALU_AND: r.result = a & b;          break;
        case ALU_OR:  r.result = a | b;          break;
        case ALU_XOR: r.result = a ^ b;          break;
        case ALU_NOT: r.result = (uint16_t)~a;   break;
        case ALU_SHL: {
            unsigned s = b & 0x0F;
            r.result = (uint16_t)(a << s);
            r.flags  = zero_negative(r.result);
            if (s && ((a >> (16 - s)) & 1)) r.flags |= FLAG_C;
            return r;
        }
        case ALU_SHR: {
            unsigned s = b & 0x0F;
            r.result = (uint16_t)(a >> s);
            r.flags  = zero_negative(r.result);
            if (s && ((a >> (s - 1)) & 1)) r.flags |= FLAG_C;
            return r;
        }
    }
    r.flags = zero_negative(r.result);
    return r;
}

const char *alu_op_name(AluOp op) {
    static const char *names[] = {
        "ADD", "SUB", "MUL", "INC", "DEC",
        "AND", "OR",  "XOR", "NOT",
        "SHL", "SHR", "CMP"
    };
    return (unsigned)op < sizeof(names) / sizeof(names[0]) ? names[op] : "?";
}
