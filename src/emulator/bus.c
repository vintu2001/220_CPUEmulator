#include "bus.h"

void bus_init(Bus *bus, Memory *memory) {
    bus->memory          = memory;
    bus->address         = 0;
    bus->data            = 0;
    bus->control         = BUS_IDLE;
    bus->width           = 0;
    bus->log_count       = 0;
    bus->total_transfers = 0;
}

void bus_clear_log(Bus *bus) {
    bus->log_count = 0;
    bus->control   = BUS_IDLE;
}

/* Latch the signals and append the transfer to this tick's log. */
static void record(Bus *bus, BusControl control, uint16_t addr,
                   uint16_t data, uint8_t width) {
    bus->control = control;
    bus->address = addr;
    bus->data    = data;
    bus->width   = width;
    bus->total_transfers++;
    if (bus->log_count < BUS_LOG_SIZE) {
        BusTransfer *t = &bus->log[bus->log_count++];
        t->control = control;
        t->address = addr;
        t->data    = data;
        t->width   = width;
    }
}

uint16_t bus_read_word(Bus *bus, uint16_t addr) {
    uint16_t value = mem_is_mmio(addr) ? mmio_read(bus->memory, addr)
                                       : mem_read_word(bus->memory, addr);
    record(bus, BUS_READ, addr, value, 2);
    return value;
}

uint8_t bus_read_byte(Bus *bus, uint16_t addr) {
    uint8_t value = mem_is_mmio(addr) ? (uint8_t)mmio_read(bus->memory, addr)
                                      : mem_read_byte(bus->memory, addr);
    record(bus, BUS_READ, addr, value, 1);
    return value;
}

void bus_write_word(Bus *bus, uint16_t addr, uint16_t value) {
    if (mem_is_mmio(addr)) mmio_write(bus->memory, addr, value);
    else                   mem_write_word(bus->memory, addr, value);
    record(bus, BUS_WRITE, addr, value, 2);
}

const char *bus_control_name(BusControl control) {
    switch (control) {
        case BUS_READ:  return "READ";
        case BUS_WRITE: return "WRITE";
        default:        return "IDLE";
    }
}
