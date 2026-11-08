#include <stdio.h>
#include <string.h>
#include "memory.h"

void mem_init(Memory *mem) {
    memset(mem, 0, sizeof(*mem));
}

/* ── RAM ──────────────────────────────────────────────────── */

uint8_t mem_read_byte(const Memory *mem, uint16_t addr) {
    return mem->data[addr];
}

void mem_write_byte(Memory *mem, uint16_t addr, uint8_t value) {
    mem->data[addr] = value;
}

uint16_t mem_read_word(const Memory *mem, uint16_t addr) {
    uint16_t next = (uint16_t)(addr + 1u);           /* wraps at 0xFFFF */
    return (uint16_t)(mem->data[addr] | (mem->data[next] << 8));
}

void mem_write_word(Memory *mem, uint16_t addr, uint16_t value) {
    uint16_t next = (uint16_t)(addr + 1u);
    mem->data[addr] = (uint8_t)(value & 0xFF);       /* low byte first */
    mem->data[next] = (uint8_t)(value >> 8);
}

/* ── Devices ──────────────────────────────────────────────── */

int mem_is_mmio(uint16_t addr) {
    return addr >= MMIO_BASE && addr <= MMIO_END;
}

uint16_t mmio_read(Memory *mem, uint16_t addr) {
    switch (addr) {
        case MMIO_TIMER_COUNT: return (uint16_t)(mem->timer_count & 0xFFFF);
        case MMIO_TIMER_CTRL:  return mem->timer_running;
        case MMIO_STDIN: {
            int c = getchar();
            return (c == EOF) ? 0 : (uint16_t)c;
        }
        default:
            /* Unassigned device addresses behave like plain storage. */
            return mem_read_word(mem, addr);
    }
}

void mmio_write(Memory *mem, uint16_t addr, uint16_t value) {
    switch (addr) {
        case MMIO_TIMER_CTRL:
            mem->timer_running = value ? 1 : 0;
            if (!value) mem->timer_count = 0;        /* stop also resets */
            break;
        case MMIO_STDOUT:
            if (mem->output_len < sizeof(mem->output) - 1) {
                mem->output[mem->output_len++] = (char)(value & 0xFF);
                mem->output[mem->output_len]   = '\0';
            }
            if (!mem->capture_output) {
                putchar(value & 0xFF);
                fflush(stdout);
            }
            break;
        default:
            mem_write_word(mem, addr, value);
            break;
    }
}

const char *mem_segment_name(uint16_t addr) {
    if (addr <= DATA_SEG_END)  return "Data";
    if (addr <= HEAP_SEG_END)  return "Heap";
    if (addr <= STACK_SEG_END) return "Stack";
    if (addr <= CODE_SEG_END)  return "Code";
    if (addr <= MMIO_END)      return "MMIO";
    return "Reserved";
}
