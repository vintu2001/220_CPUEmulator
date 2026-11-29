#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "isa_table.h"

/* ============================================================
   The Emu16 instruction table. Rows are in opcode order so that
   table[opcode] is the row for that opcode.
   ============================================================ */

#define ROW(name, op, fmt, modes, syntax, operation, flags, group, m, d, s, e) \
    { name, op, fmt, modes, syntax, operation, flags, group, m, d, s, e }

static const IsaEntry table[NUM_OPCODES] = {
    ROW("NOP",   OP_NOP,   FMT_NONE,      MODES_REG, "NOP",
        "no operation",                         "unchanged", "System",     MODE_REG, 0, 0, 0),
    ROW("HALT",  OP_HALT,  FMT_NONE,      MODES_REG, "HALT",
        "stop the CPU clock",                   "unchanged", "System",     MODE_REG, 0, 0, 0),
    ROW("MOV",   OP_MOV,   FMT_REG_SRC,   MODES_REG | MODES_IMM, "MOV Rd, Rs|#imm6",
        "Rd <- Rs or imm6",                     "unchanged", "Data move",  MODE_IMM, REG_R0, 5, 0),
    ROW("LOAD",  OP_LOAD,  FMT_REG_SRC,   MODES_DIR | MODES_IND, "LOAD Rd, [addr]|[Rs]",
        "Rd <- RAM[addr] or RAM[Rs]",           "unchanged", "Data move",  MODE_DIRECT, REG_R0, 0, 0x0000),
    ROW("STORE", OP_STORE, FMT_REG_SRC,   MODES_DIR | MODES_IND, "STORE Rd, [addr]|[Rs]",
        "RAM[addr] or RAM[Rs] <- Rd",           "unchanged", "Data move",  MODE_DIRECT, REG_R0, 0, 0x0004),
    ROW("PUSH",  OP_PUSH,  FMT_REG,       MODES_REG, "PUSH Rd",
        "SP <- SP-2; RAM[SP] <- Rd",            "unchanged", "Data move",  MODE_REG, REG_R0, 0, 0),
    ROW("POP",   OP_POP,   FMT_REG,       MODES_REG, "POP Rd",
        "Rd <- RAM[SP]; SP <- SP+2",            "unchanged", "Data move",  MODE_REG, REG_R1, 0, 0),
    ROW("ADD",   OP_ADD,   FMT_REG_SRC,   MODES_ALL, "ADD Rd, src",
        "Rd <- Rd + src",                       "Z N C V", "Arithmetic", MODE_REG, REG_R0, REG_R1, 0),
    ROW("SUB",   OP_SUB,   FMT_REG_SRC,   MODES_ALL, "SUB Rd, src",
        "Rd <- Rd - src",                       "Z N C V", "Arithmetic", MODE_IMM, REG_R0, 1, 0),
    ROW("MUL",   OP_MUL,   FMT_REG_SRC,   MODES_ALL, "MUL Rd, src",
        "Rd <- Rd * src (low 16 bits)",         "Z N C, V=0", "Arithmetic", MODE_REG, REG_R0, REG_R1, 0),
    ROW("INC",   OP_INC,   FMT_REG,       MODES_REG, "INC Rd",
        "Rd <- Rd + 1",                         "Z N C V", "Arithmetic", MODE_REG, REG_R1, 0, 0),
    ROW("DEC",   OP_DEC,   FMT_REG,       MODES_REG, "DEC Rd",
        "Rd <- Rd - 1",                         "Z N C V", "Arithmetic", MODE_REG, REG_R1, 0, 0),
    ROW("AND",   OP_AND,   FMT_REG_SRC,   MODES_ALL, "AND Rd, src",
        "Rd <- Rd AND src",                     "Z N, C=V=0", "Logic",      MODE_REG, REG_R0, REG_R1, 0),
    ROW("OR",    OP_OR,    FMT_REG_SRC,   MODES_ALL, "OR Rd, src",
        "Rd <- Rd OR src",                      "Z N, C=V=0", "Logic",      MODE_REG, REG_R0, REG_R1, 0),
    ROW("XOR",   OP_XOR,   FMT_REG_SRC,   MODES_ALL, "XOR Rd, src",
        "Rd <- Rd XOR src",                     "Z N, C=V=0", "Logic",      MODE_REG, REG_R0, REG_R0, 0),
    ROW("NOT",   OP_NOT,   FMT_REG,       MODES_REG, "NOT Rd",
        "Rd <- NOT Rd",                         "Z N, C=V=0", "Logic",      MODE_REG, REG_R0, 0, 0),
    ROW("SHL",   OP_SHL,   FMT_REG_SRC,   MODES_IMM, "SHL Rd, #0..15",
        "Rd <- Rd << imm",                      "Z N C, V=0", "Logic",      MODE_IMM, REG_R0, 2, 0),
    ROW("SHR",   OP_SHR,   FMT_REG_SRC,   MODES_IMM, "SHR Rd, #0..15",
        "Rd <- Rd >> imm (logical)",            "Z N C, V=0", "Logic",      MODE_IMM, REG_R0, 1, 0),
    ROW("CMP",   OP_CMP,   FMT_REG_SRC,   MODES_ALL, "CMP Rd, src",
        "FLAGS <- Rd - src (Rd unchanged)",     "Z N C V", "Compare",    MODE_IMM, REG_R0, 2, 0),
    ROW("JMP",   OP_JMP,   FMT_TARGET,    MODES_DIR, "JMP label",
        "PC <- addr",                           "unchanged", "Branch",     MODE_DIRECT, 0, 0, 0x2008),
    ROW("JZ",    OP_JZ,    FMT_TARGET,    MODES_DIR, "JZ label",
        "if Z=1: PC <- addr",                   "unchanged", "Branch",     MODE_DIRECT, 0, 0, 0x2020),
    ROW("JNZ",   OP_JNZ,   FMT_TARGET,    MODES_DIR, "JNZ label",
        "if Z=0: PC <- addr",                   "unchanged", "Branch",     MODE_DIRECT, 0, 0, 0x2006),
    ROW("JL",    OP_JL,    FMT_TARGET,    MODES_DIR, "JL label",
        "if N!=V (signed <): PC <- addr",       "unchanged", "Branch",     MODE_DIRECT, 0, 0, 0x2020),
    ROW("JGE",   OP_JGE,   FMT_TARGET,    MODES_DIR, "JGE label",
        "if N=V (signed >=): PC <- addr",       "unchanged", "Branch",     MODE_DIRECT, 0, 0, 0x2020),
    ROW("JC",    OP_JC,    FMT_TARGET,    MODES_DIR, "JC label",
        "if C=1: PC <- addr",                   "unchanged", "Branch",     MODE_DIRECT, 0, 0, 0x2020),
    ROW("CALL",  OP_CALL,  FMT_TARGET,    MODES_DIR, "CALL label",
        "push return address; PC <- addr",      "unchanged", "Subroutine", MODE_DIRECT, 0, 0, 0x200C),
    ROW("RET",   OP_RET,   FMT_NONE,      MODES_REG, "RET",
        "PC <- pop return address",             "unchanged", "Subroutine", MODE_REG, 0, 0, 0),
    ROW("IN",    OP_IN,    FMT_REG_PORT,  MODES_DIR, "IN Rd, [port]",
        "Rd <- device[port]",                   "unchanged", "I/O",        MODE_DIRECT, REG_R0, 0, 0xF000),
    ROW("OUT",   OP_OUT,   FMT_REG_PORT,  MODES_DIR, "OUT Rd, [port]",
        "device[port] <- Rd",                   "unchanged", "I/O",        MODE_DIRECT, REG_R0, 0, 0xF002),
    ROW("LOADB", OP_LOADB, FMT_REG_SRC,   MODES_IND, "LOADB Rd, [Rs]",
        "Rd <- byte RAM[Rs] (zero-extended)",   "unchanged", "Data move",  MODE_INDIRECT, REG_R0, REG_R3, 0),
    ROW("MOVW",  OP_MOVW,  FMT_REG_IMM16, MODES_DIR, "MOVW Rd, #imm16|label",
        "Rd <- imm16 (extension word)",         "unchanged", "Data move",  MODE_DIRECT, REG_R3, 0, 0x2004),
};

static const char *mode_names[4] = { "REG", "IMM", "DIRECT", "INDIRECT" };
static const char *reg_names[4]  = { "R0", "R1", "R2", "R3" };

const IsaEntry *isa_lookup(uint8_t opcode) {
    return opcode < NUM_OPCODES ? &table[opcode] : NULL;
}

const IsaEntry *isa_find(const char *mnemonic) {
    if (!mnemonic) return NULL;
    for (int i = 0; i < NUM_OPCODES; i++) {
        const char *a = table[i].mnemonic, *b = mnemonic;
        while (*a && *b && toupper((unsigned char)*a) == toupper((unsigned char)*b)) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0') return &table[i];
    }
    return NULL;
}

int isa_count(void) { return NUM_OPCODES; }

const IsaEntry *isa_entry(int index) {
    return (index >= 0 && index < NUM_OPCODES) ? &table[index] : NULL;
}

const char *isa_mode_name(uint8_t mode) { return mode_names[mode & 3]; }

int isa_has_extension(uint16_t word) { return INSTR_MODE(word) == MODE_DIRECT; }

int isa_is_valid(uint16_t word) {
    const IsaEntry *e = isa_lookup(INSTR_OPCODE(word));
    return e && (e->modes & (1u << INSTR_MODE(word)));
}

void isa_format_bits8(uint8_t value, char out[9]) {
    for (int i = 0; i < 8; i++)
        out[i] = (value & (0x80 >> i)) ? '1' : '0';
    out[8] = '\0';
}

void isa_format_bits16(uint16_t value, char out[18]) {
    isa_format_bits8((uint8_t)(value >> 8), out);
    out[8] = ' ';
    isa_format_bits8((uint8_t)value, out + 9);
}

void isa_format_fields(uint16_t word, char out[20]) {
    /* opcode(6) mode(2) dst(2) src(6), separated by spaces */
    static const int widths[4] = { 6, 2, 2, 6 };
    int bit = 15, pos = 0;
    for (int field = 0; field < 4; field++) {
        if (field) out[pos++] = ' ';
        for (int i = 0; i < widths[field]; i++, bit--)
            out[pos++] = (word >> bit) & 1 ? '1' : '0';
    }
    out[pos] = '\0';
}

int isa_disassemble(uint16_t word, uint16_t ext, char *out, size_t out_size) {
    const IsaEntry *e = isa_lookup(INSTR_OPCODE(word));
    uint8_t mode = INSTR_MODE(word);
    const char *rd = reg_names[INSTR_DST(word)];
    const char *rs = reg_names[INSTR_SRC_REG(word)];
    int size = isa_has_extension(word) ? 4 : 2;

    if (!e || !(e->modes & (1u << mode))) {
        snprintf(out, out_size, "??? (invalid)");
        return 2;
    }

    switch (e->format) {
        case FMT_NONE:
            snprintf(out, out_size, "%s", e->mnemonic);
            break;
        case FMT_REG:
            snprintf(out, out_size, "%s %s", e->mnemonic, rd);
            break;
        case FMT_TARGET:
            snprintf(out, out_size, "%s 0x%04X", e->mnemonic, ext);
            break;
        case FMT_REG_PORT:
            snprintf(out, out_size, "%s %s, [0x%04X]", e->mnemonic, rd, ext);
            break;
        case FMT_REG_IMM16:
            snprintf(out, out_size, "%s %s, #0x%04X", e->mnemonic, rd, ext);
            break;
        case FMT_REG_SRC:
            switch (mode) {
                case MODE_REG:
                    snprintf(out, out_size, "%s %s, %s", e->mnemonic, rd, rs);
                    break;
                case MODE_IMM:
                    snprintf(out, out_size, "%s %s, #%d", e->mnemonic, rd,
                             SIGN_EXT6(INSTR_SRC(word)));
                    break;
                case MODE_DIRECT:
                    snprintf(out, out_size, "%s %s, [0x%04X]", e->mnemonic, rd, ext);
                    break;
                default:
                    snprintf(out, out_size, "%s %s, [%s]", e->mnemonic, rd, rs);
                    break;
            }
            break;
    }
    return size;
}
