#ifndef MEMORY_H
#define MEMORY_H

#include <stdint.h>
#include "isa.h"

/* ============================================================
   RAM and memory-mapped devices.

   The CPU never calls these functions directly. It goes through
   the bus (bus.h), which decides whether an address belongs to
   RAM or to a device. The display code reads `data` directly
   because looking at memory must not trigger device side effects.
   ============================================================ */
typedef struct {
    uint8_t  data[MEM_SIZE];   /* 64 KiB of byte-addressed RAM    */
    uint32_t timer_count;      /* MMIO timer: ticks once per instruction */
    uint8_t  timer_running;    /* 1 while the timer is started    */

    /* Characters written to STDOUT (0xF002). When capture_output is
       0 they are also printed immediately; the step and layout
       views set it to 1 so program output does not interleave
       with their tables. */
    uint8_t  capture_output;
    char     output[512];
    uint32_t output_len;
} Memory;

void     mem_init(Memory *mem);

/* RAM access. Words are little endian; addresses wrap at 0xFFFF. */
uint8_t  mem_read_byte (const Memory *mem, uint16_t addr);
void     mem_write_byte(Memory *mem, uint16_t addr, uint8_t value);
uint16_t mem_read_word (const Memory *mem, uint16_t addr);
void     mem_write_word(Memory *mem, uint16_t addr, uint16_t value);

/* 1 if the address is in the MMIO device window 0xF000-0xF0FF */
int      mem_is_mmio(uint16_t addr);

/* Device registers (timer, character output, character input) */
uint16_t mmio_read (Memory *mem, uint16_t addr);
void     mmio_write(Memory *mem, uint16_t addr, uint16_t value);

/* Name of the segment that holds an address: "Data", "Heap",
   "Stack", "Code", "MMIO", or "Reserved" */
const char *mem_segment_name(uint16_t addr);

#endif /* MEMORY_H */
