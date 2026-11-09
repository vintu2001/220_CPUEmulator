/* Unit tests for the ALU: results and Z N C V flags for every operation. */
#include "alu.h"
#include "check.h"
#include "isa.h"

static int is(ALUResult r, uint16_t result, uint8_t flags) {
    return r.result == result && r.flags == flags;
}

static void test_add(void) {
    CHECK(is(alu_compute(ALU_ADD, 5, 7), 12, 0),                    "ADD 5+7 = 12, no flags");
    CHECK(is(alu_compute(ALU_ADD, 0, 0), 0, FLAG_Z),                "ADD 0+0 sets Z");
    CHECK(is(alu_compute(ALU_ADD, 0xFFFF, 1), 0, FLAG_Z | FLAG_C),  "ADD 0xFFFF+1 wraps, Z and C");
    CHECK(is(alu_compute(ALU_ADD, 0x7FFF, 1), 0x8000, FLAG_N | FLAG_V),
          "ADD 0x7FFF+1 signed overflow: N and V");
    CHECK(is(alu_compute(ALU_ADD, 0x8000, 0x8000), 0, FLAG_Z | FLAG_C | FLAG_V),
          "ADD -32768 + -32768: Z, C, V");
    CHECK(is(alu_compute(ALU_INC, 9, 1), 10, 0),                    "INC 9 = 10");
    CHECK(is(alu_compute(ALU_INC, 0xFFFF, 1), 0, FLAG_Z | FLAG_C),  "INC 0xFFFF wraps");
}

static void test_sub(void) {
    CHECK(is(alu_compute(ALU_SUB, 10, 3), 7, 0),                    "SUB 10-3 = 7");
    CHECK(is(alu_compute(ALU_SUB, 5, 5), 0, FLAG_Z),                "SUB 5-5 sets Z");
    CHECK(is(alu_compute(ALU_SUB, 3, 10), 0xFFF9, FLAG_N | FLAG_C), "SUB 3-10: N and borrow C");
    CHECK(is(alu_compute(ALU_SUB, 0x8000, 1), 0x7FFF, FLAG_V),      "SUB -32768-1: V");
    CHECK(is(alu_compute(ALU_DEC, 1, 1), 0, FLAG_Z),                "DEC 1 = 0 sets Z");
    CHECK(is(alu_compute(ALU_DEC, 0, 1), 0xFFFF, FLAG_N | FLAG_C),  "DEC 0 wraps to 0xFFFF");
    CHECK(is(alu_compute(ALU_CMP, 1, 2), 0xFFFF, FLAG_N | FLAG_C),  "CMP 1,2: less (N, C)");
    CHECK(is(alu_compute(ALU_CMP, 2, 2), 0, FLAG_Z),                "CMP 2,2: equal (Z)");
}

static void test_mul(void) {
    CHECK(is(alu_compute(ALU_MUL, 6, 7), 42, 0),                    "MUL 6*7 = 42");
    CHECK(is(alu_compute(ALU_MUL, 8, 8), 64, 0),                    "MUL 8*8 = 64");
    CHECK(is(alu_compute(ALU_MUL, 0, 9), 0, FLAG_Z),                "MUL by 0 sets Z");
    CHECK(is(alu_compute(ALU_MUL, 0x100, 0x100), 0, FLAG_Z | FLAG_C), "MUL overflow sets C");
    CHECK(is(alu_compute(ALU_MUL, 8064, 5), 40320, FLAG_N),         "MUL 8064*5 = 40320 fits in 16 bits (bit 15 set)");
}

static void test_logic(void) {
    CHECK(is(alu_compute(ALU_AND, 0xFF00, 0x0FF0), 0x0F00, 0),      "AND");
    CHECK(is(alu_compute(ALU_AND, 0xF0F0, 0x0F0F), 0, FLAG_Z),      "AND to zero sets Z");
    CHECK(is(alu_compute(ALU_OR, 0xF0F0, 0x0F0F), 0xFFFF, FLAG_N),  "OR");
    CHECK(is(alu_compute(ALU_XOR, 0xAAAA, 0xAAAA), 0, FLAG_Z),      "XOR self is 0");
    CHECK(is(alu_compute(ALU_NOT, 0xFFFF, 0), 0, FLAG_Z),           "NOT 0xFFFF = 0");
    CHECK(is(alu_compute(ALU_NOT, 0, 0), 0xFFFF, FLAG_N),           "NOT 0 = 0xFFFF");
}

static void test_shift(void) {
    CHECK(is(alu_compute(ALU_SHL, 1, 3), 8, 0),                     "SHL 1<<3 = 8");
    CHECK(is(alu_compute(ALU_SHL, 18, 2), 72, 0),                   "SHL 18<<2 = 72 ('H')");
    CHECK(is(alu_compute(ALU_SHL, 0xAAAA, 1), 0x5554, FLAG_C),      "SHL carries out bit 15");
    CHECK(is(alu_compute(ALU_SHL, 0x8000, 1), 0, FLAG_Z | FLAG_C),  "SHL to zero: Z and C");
    CHECK(is(alu_compute(ALU_SHL, 5, 0), 5, 0),                     "SHL by 0 leaves value");
    CHECK(is(alu_compute(ALU_SHR, 0x00F0, 4), 0x000F, 0),           "SHR 0xF0>>4 = 0x0F");
    CHECK(is(alu_compute(ALU_SHR, 3, 1), 1, FLAG_C),                "SHR shifts out a 1: C");
    CHECK(is(alu_compute(ALU_SHR, 1, 1), 0, FLAG_Z | FLAG_C),       "SHR to zero: Z and C");
}

int main(void) {
    test_add();
    test_sub();
    test_mul();
    test_logic();
    test_shift();
    return check_summary("test_alu");
}
