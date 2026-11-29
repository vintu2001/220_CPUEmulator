#include <stdarg.h>
#include <string.h>
#include "display.h"
#include "isa_table.h"

/* Column where continuation lines of a clock tick start */
#define TICK_INDENT "                      "
#define LINE_WIDTH  100

void display_flags(char out[20], uint8_t flags) {
    snprintf(out, 20, "Z=%d N=%d C=%d V=%d",
             !!(flags & FLAG_Z), !!(flags & FLAG_N),
             !!(flags & FLAG_C), !!(flags & FLAG_V));
}

const char *display_stack_tag(StackTag tag) {
    switch (tag) {
        case STACK_TAG_RETURN:   return "return address (pushed by CALL)";
        case STACK_TAG_SAVED_R0: return "saved R0 (PUSH R0)";
        case STACK_TAG_SAVED_R1: return "saved R1 (PUSH R1)";
        case STACK_TAG_SAVED_R2: return "saved R2 (PUSH R2)";
        case STACK_TAG_SAVED_R3: return "saved R3 (PUSH R3)";
        default:                 return "";
    }
}

static char ascii(uint8_t b) { return (b >= 0x20 && b <= 0x7E) ? (char)b : '.'; }

void display_call_text(char *out, size_t size, const char *name,
                       const uint16_t *args, int count) {
    size_t n = (size_t)snprintf(out, size, "%s(", name);
    for (int i = 0; i < count && n < size; i++) {
        const char *sep = i ? ", " : "";
        if (args[i] >= 0x21 && args[i] <= 0x7E)
            n += (size_t)snprintf(out + n, size - n, "%s'%c'", sep, (char)args[i]);
        else
            n += (size_t)snprintf(out + n, size - n, "%s%u", sep, args[i]);
    }
    if (n < size) snprintf(out + n, size - n, ")");
}

static uint16_t word_at(const Memory *mem, uint16_t addr) {
    return mem_read_word(mem, addr);
}

/* ============================================================
   Program listing
   ============================================================ */
void display_code_map(const Memory *mem, uint32_t size, uint8_t *kinds) {
    uint32_t words = (size + 1) / 2;
    for (uint32_t i = 0; i < words; i++) {
        uint16_t w = word_at(mem, (uint16_t)(CODE_SEG_BASE + 2 * i));
        kinds[i] = CODE_WORD_INSTR;
        if (isa_has_extension(w) && i + 1 < words) kinds[++i] = CODE_WORD_EXT;
    }
}

void display_load_listing(FILE *f, const Memory *mem, uint32_t size,
                          const uint8_t *kinds, const char *indent) {
    fprintf(f, "%sAddr    Word  Binary in RAM order (opcode mode dst src)  Instruction\n", indent);
    fprintf(f, "%s------  ----  -----------------------------------------  -----------\n", indent);
    for (uint32_t off = 0; off < size; off += 2) {
        uint16_t addr = (uint16_t)(CODE_SEG_BASE + off);
        uint16_t w = word_at(mem, addr);
        char bits[20], text[48];
        if (kinds[off / 2] == CODE_WORD_EXT) {
            uint16_t prev = word_at(mem, (uint16_t)(addr - 2));
            const IsaEntry *e = isa_lookup(INSTR_OPCODE(prev));
            const char *what = "data address";
            if (e && e->format == FMT_TARGET)    what = e->opcode == OP_CALL ? "call target" : "jump target";
            if (e && e->format == FMT_REG_PORT)  what = "device port";
            if (e && e->format == FMT_REG_IMM16) what = "16-bit constant";
            isa_format_bits16(w, bits);
            fprintf(f, "%s0x%04X  %04X  %-41s    (extension word: %s 0x%04X)\n",
                    indent, addr, w, bits, what, w);
        } else {
            uint16_t ext = word_at(mem, (uint16_t)(addr + 2));
            isa_format_fields(w, bits);
            isa_disassemble(w, ext, text, sizeof(text));
            fprintf(f, "%s0x%04X  %04X  %-41s  %s\n", indent, addr, w, bits, text);
        }
    }
}

/* ============================================================
   RAM rows
   ============================================================ */
void display_ram_header(FILE *f, const char *indent) {
    fprintf(f, "%s  Seg    Addr    Hex    Binary             ASCII  Word    Decimal  Meaning\n", indent);
    fprintf(f, "%s  -----  ------  -----  -----------------  -----  ------  -------  -------\n", indent);
}

static void meaning(const RamView *v, uint16_t addr, char *out, size_t size) {
    out[0] = '\0';
    for (int i = 0; i < v->name_count; i++)
        if (v->names[i].addr == addr) snprintf(out, size, "%s", v->names[i].label);

    if (addr >= CODE_SEG_BASE && addr < CODE_SEG_BASE + v->code_size && v->code_kind) {
        uint32_t index = (addr - CODE_SEG_BASE) / 2;
        if (v->code_kind[index] == CODE_WORD_EXT) {
            snprintf(out, size, "  (extension word)");
        } else {
            char text[48];
            isa_disassemble(word_at(v->mem, addr), word_at(v->mem, (uint16_t)(addr + 2)),
                            text, sizeof(text));
            snprintf(out, size, "%s", text);
        }
        if (v->cpu && v->cpu->pc == addr && !v->cpu->halted)
            strncat(out, "   <- PC (next fetch)", size - strlen(out) - 1);
    }

    if (v->cpu && addr >= STACK_SEG_BASE && addr <= STACK_SEG_END) {
        StackTag tag = cpu_stack_tag(v->cpu, addr);
        if (addr < v->cpu->sp) {
            if (tag != STACK_TAG_NONE) snprintf(out, size, "(free) old %s", display_stack_tag(tag));
        } else if (tag != STACK_TAG_NONE && v->frame_args) {
            /* The frame's return address is the nearest one at or above addr */
            uint32_t ret = addr;
            while (ret <= STACK_SEG_END && cpu_stack_tag(v->cpu, (uint16_t)ret) != STACK_TAG_RETURN)
                ret += 2;
            char frame[64] = "", call[48];
            if (ret <= STACK_SEG_END) {
                display_call_text(call, sizeof(call), v->call_name ? v->call_name : "call",
                                  &v->frame_args[(ret - STACK_SEG_BASE) / 2 * 4],
                                  v->frame_arg_count);
                snprintf(frame, sizeof(frame), "%s: ", call);
            }
            uint16_t w = word_at(v->mem, addr);
            if (tag == STACK_TAG_RETURN)
                snprintf(out, size, "%sreturn address (to 0x%04X)", frame, w);
            else if (w >= 0x21 && w <= 0x7E)
                snprintf(out, size, "%ssaved R%d = %u '%c'", frame, tag - STACK_TAG_SAVED_R0,
                         w, (char)w);
            else
                snprintf(out, size, "%ssaved R%d = %u", frame, tag - STACK_TAG_SAVED_R0, w);
        } else if (tag != STACK_TAG_NONE) {
            snprintf(out, size, "%s", display_stack_tag(tag));
        }
        if (addr == v->cpu->sp)
            strncat(out, "   <- SP (top of stack)", size - strlen(out) - 1);
    }
}

void display_ram_rows(FILE *f, const RamView *v, uint16_t base,
                      uint32_t len, const char *indent) {
    base &= 0xFFFE;
    for (uint32_t off = 0; off < len; off += 2) {
        uint16_t addr = (uint16_t)(base + off);
        uint8_t  lo = v->mem->data[addr];
        uint8_t  hi = v->mem->data[(uint16_t)(addr + 1)];
        int changed = v->prev && (v->prev->data[addr] != lo ||
                                  v->prev->data[(uint16_t)(addr + 1)] != hi);
        char b0[9], b1[9], text[96];
        isa_format_bits8(lo, b0);
        isa_format_bits8(hi, b1);
        meaning(v, addr, text, sizeof(text));
        uint16_t w = (uint16_t)(lo | hi << 8);
        fprintf(f, "%s%c %-5s  0x%04X  %02X %02X  %s %s  %c%c     0x%04X  %7u  %s\n",
                indent, changed ? '*' : ' ', mem_segment_name(addr), addr, lo, hi,
                b0, b1, ascii(lo), ascii(hi), w, w, text);
    }
}

/* ============================================================
   CPU panel
   ============================================================ */
static char mark(int changed) { return changed ? '*' : ' '; }

void display_cpu(FILE *f, const CPU *c, const CPU *p, const char *indent) {
    char flags[20];
    display_flags(flags, c->flags);
    fprintf(f, "%sSPR  PC=0x%04X%c  SP=0x%04X%c  IR=0x%04X%c  MAR=0x%04X%c  MDR=0x%04X%c  "
               "FLAGS %s%c\n", indent,
            c->pc,  mark(p && p->pc  != c->pc),
            c->sp,  mark(p && p->sp  != c->sp),
            c->ir,  mark(p && p->ir  != c->ir),
            c->mar, mark(p && p->mar != c->mar),
            c->mdr, mark(p && p->mdr != c->mdr),
            flags,  mark(p && p->flags != c->flags));

    for (int r = 0; r < NUM_GP_REGS; r++) {
        uint16_t v = c->registers[r];
        char bits[18], dec[32];
        isa_format_bits16(v, bits);
        if (v & 0x8000) snprintf(dec, sizeof(dec), "%u, signed %d", v, (int16_t)v);
        else            snprintf(dec, sizeof(dec), "%u", v);
        fprintf(f, "%s%s  R%d=0x%04X%c  %s  (%s)\n", indent, r == 0 ? "GPR" : "   ",
                r, v, mark(p && p->registers[r] != v), bits, dec);
    }

    if (c->alu.active) {
        char af[20];
        display_flags(af, c->alu.flags);
        fprintf(f, "%sALU  %-3s  A=0x%04X (%u)  B=0x%04X (%u)  result=0x%04X (%u)  flags %s\n",
                indent, alu_op_name(c->alu.op), c->alu.a, c->alu.a, c->alu.b, c->alu.b,
                c->alu.result, c->alu.result, af);
    } else {
        const IsaEntry *e = isa_lookup(c->decoded.opcode);
        if (c->instruction_count == 0 && c->clock_ticks == 0)
            fprintf(f, "%sALU  idle (no instruction executed yet)\n", indent);
        else if (c->last_phase != PHASE_EXECUTE)
            fprintf(f, "%sALU  idle (the ALU works in the EXECUTE phase)\n", indent);
        else
            fprintf(f, "%sALU  idle (%s does not use the ALU)\n", indent,
                    e ? e->mnemonic : "this instruction");
    }
}

/* ============================================================
   Clock ticks
   ============================================================ */

/* Append text to a line, wrapping at LINE_WIDTH */
typedef struct { FILE *f; int col; int first; } Effects;

static void effect(Effects *e, const char *fmt, ...) {
    char text[160];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    int len = (int)strlen(text);
    if (!e->first && e->col + 2 + len > LINE_WIDTH) {
        fprintf(e->f, "\n%s", TICK_INDENT);
        e->col = (int)strlen(TICK_INDENT);
    } else if (!e->first) {
        fputs("; ", e->f);
        e->col += 2;
    }
    fputs(text, e->f);
    e->col += len;
    e->first = 0;
}

static void bus_effects(Effects *e, const Bus *bus) {
    for (int i = 0; i < bus->log_count; i++) {
        const BusTransfer *t = &bus->log[i];
        if (t->control == BUS_WRITE && t->address == MMIO_STDOUT) {
            char ch = (char)(t->data & 0xFF);
            if (ch == '\n') effect(e, "bus WRITE [0xF002] <- 0x%04X (prints '\\n')", t->data);
            else effect(e, "bus WRITE [0xF002] <- 0x%04X (prints '%c')", t->data, ascii((uint8_t)ch));
        } else if (t->control == BUS_WRITE) {
            effect(e, "bus WRITE [0x%04X] <- 0x%04X", t->address, t->data);
        } else if (t->width == 1) {
            effect(e, "bus READ byte [0x%04X] -> 0x%02X", t->address, t->data);
        } else {
            effect(e, "bus READ [0x%04X] -> 0x%04X", t->address, t->data);
        }
    }
}

static void describe_decode(Effects *e, const CPU *a) {
    const Decoded *d = &a->decoded;
    const IsaEntry *entry = isa_lookup(d->opcode);
    char bits[20];
    isa_format_fields(a->ir, bits);
    if (!entry) {
        effect(e, "IR %s: opcode %02X is undefined", bits, d->opcode);
        return;
    }
    char text[96];
    int n = snprintf(text, sizeof(text), "IR %s -> %s, mode %s",
                     bits, entry->mnemonic, isa_mode_name(d->mode));
    if (entry->format != FMT_NONE && entry->format != FMT_TARGET)
        n += snprintf(text + n, sizeof(text) - (size_t)n, ", dst R%d", d->dst);
    if (entry->format == FMT_REG_SRC) {
        switch (d->mode) {
            case MODE_REG: snprintf(text + n, sizeof(text) - (size_t)n, ", src R%d", d->src & 3); break;
            case MODE_IMM: snprintf(text + n, sizeof(text) - (size_t)n, ", src #%d", SIGN_EXT6(d->src)); break;
            case MODE_INDIRECT: snprintf(text + n, sizeof(text) - (size_t)n, ", src [R%d]", d->src & 3); break;
            default: break;
        }
    }
    effect(e, "%s", text);
}

static int is_branch(uint8_t op) {
    return op == OP_JMP || op == OP_JZ || op == OP_JNZ || op == OP_JL ||
           op == OP_JGE || op == OP_JC;
}

void display_tick(FILE *f, const CPU *b, const CPU *a) {
    Effects e = { f, 0, 1 };
    fprintf(f, "  clock %3llu  %-7s  ", (unsigned long long)a->clock_ticks,
            cpu_phase_name(a->last_phase));
    e.col = (int)strlen(TICK_INDENT);

    switch (a->last_phase) {
        case PHASE_FETCH:
            effect(&e, "MAR <- PC = 0x%04X", a->mar);
            effect(&e, "bus READ [0x%04X] -> MDR = 0x%04X", a->mar, a->mdr);
            effect(&e, "IR <- MDR");
            effect(&e, "PC <- PC + 2 = 0x%04X", a->pc);
            break;

        case PHASE_DECODE:
            describe_decode(&e, a);
            if (a->decoded.has_ext) {
                effect(&e, "extension word:");
                bus_effects(&e, a->bus);
                effect(&e, "PC <- 0x%04X", a->pc);
            }
            break;

        case PHASE_EXECUTE: {
            uint8_t op = a->decoded.opcode;
            bus_effects(&e, a->bus);
            if (a->alu.active)
                effect(&e, "ALU %s(%u, %u) = %u", alu_op_name(a->alu.op),
                       a->alu.a, a->alu.b, a->alu.result);
            for (int r = 0; r < NUM_GP_REGS; r++)
                if (a->registers[r] != b->registers[r])
                    effect(&e, "R%d <- 0x%04X", r, a->registers[r]);
            if (a->sp != b->sp) effect(&e, "SP <- 0x%04X", a->sp);
            if (a->alu.active) {
                char fl[20];
                display_flags(fl, a->flags);
                effect(&e, "FLAGS <- %s", fl);
            }
            if (a->pc != b->pc) effect(&e, "PC <- 0x%04X%s", a->pc,
                                       is_branch(op) && op != OP_JMP ? " (condition true: jump)" : "");
            else if (is_branch(op)) effect(&e, "condition false: no jump");
            if (op == OP_HALT && !a->fault) effect(&e, "HALT: clock stops");
            if (e.first && !a->fault) effect(&e, "no change");
            break;
        }
    }
    if (a->fault) {
        char text[160];
        cpu_fault_message(a, text, sizeof(text));
        effect(&e, "FAULT: %s", text);
    }
    fputc('\n', f);
}
