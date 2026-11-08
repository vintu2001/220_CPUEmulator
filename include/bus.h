#ifndef BUS_H
#define BUS_H

#include <stdint.h>
#include "memory.h"

/* ============================================================
   System bus between the CPU and memory.

   Three groups of signals, as in the CPU-Bus-RAM diagram:
     address bus  16 bits, driven by the CPU (from MAR)
     data bus     16 bits, carries the word read or written (MDR)
     control      READ or WRITE, plus the transfer width

   The bus decodes the address: 0xF000-0xF0FF goes to the devices,
   everything else goes to RAM. Each transfer is also logged so the
   display can show what happened on the bus during a clock tick.
   ============================================================ */

typedef enum { BUS_IDLE, BUS_READ, BUS_WRITE } BusControl;

typedef struct {
    BusControl control;
    uint16_t   address;
    uint16_t   data;
    uint8_t    width;      /* 1 = byte, 2 = word */
} BusTransfer;

#define BUS_LOG_SIZE 4     /* most transfers in one clock tick is 1 */

typedef struct {
    Memory     *memory;

    /* Current signal values (latched after the last transfer) */
    uint16_t    address;
    uint16_t    data;
    BusControl  control;
    uint8_t     width;

    /* Transfers since the last bus_clear_log() */
    BusTransfer log[BUS_LOG_SIZE];
    int         log_count;
    uint64_t    total_transfers;
} Bus;

void     bus_init(Bus *bus, Memory *memory);

uint16_t bus_read_word (Bus *bus, uint16_t addr);
uint8_t  bus_read_byte (Bus *bus, uint16_t addr);
void     bus_write_word(Bus *bus, uint16_t addr, uint16_t value);

/* Start a new clock tick: forget logged transfers, control = IDLE */
void     bus_clear_log(Bus *bus);

const char *bus_control_name(BusControl control);

#endif /* BUS_H */
