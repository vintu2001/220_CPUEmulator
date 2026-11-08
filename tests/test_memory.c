/* Unit tests for RAM, memory-mapped devices, and the bus. */
#include <string.h>
#include "bus.h"
#include "check.h"
#include "memory.h"

static Memory mem;

static void test_ram(void) {
    mem_init(&mem);
    CHECK(mem.data[0x0000] == 0 && mem.data[0x2000] == 0 && mem.data[0xFFFF] == 0,
          "init: RAM is zero");

    mem_write_byte(&mem, 0x0010, 0xAB);
    CHECK(mem_read_byte(&mem, 0x0010) == 0xAB, "byte round trip");

    mem_write_word(&mem, 0x0020, 0x1234);
    CHECK(mem.data[0x0020] == 0x34 && mem.data[0x0021] == 0x12,
          "word stored little endian (low byte first)");
    CHECK(mem_read_word(&mem, 0x0020) == 0x1234, "word round trip");

    mem_write_byte(&mem, 0x0030, 0x34);
    mem_write_byte(&mem, 0x0031, 0x12);
    CHECK(mem_read_word(&mem, 0x0030) == 0x1234, "two bytes read as one word");

    mem_write_word(&mem, 0xFFFF, 0xA1B2);
    CHECK(mem.data[0xFFFF] == 0xB2 && mem.data[0x0000] == 0xA1, "word write wraps at 0xFFFF");
    CHECK(mem_read_word(&mem, 0xFFFF) == 0xA1B2, "word read wraps at 0xFFFF");
}

static void test_segments(void) {
    CHECK(strcmp(mem_segment_name(0x0000), "Data")  == 0, "0x0000 is Data");
    CHECK(strcmp(mem_segment_name(0x07FF), "Data")  == 0, "0x07FF is Data");
    CHECK(strcmp(mem_segment_name(0x0800), "Heap")  == 0, "0x0800 is Heap");
    CHECK(strcmp(mem_segment_name(0x1000), "Stack") == 0, "0x1000 is Stack");
    CHECK(strcmp(mem_segment_name(0x1FFF), "Stack") == 0, "0x1FFF is Stack");
    CHECK(strcmp(mem_segment_name(0x2000), "Code")  == 0, "0x2000 is Code");
    CHECK(strcmp(mem_segment_name(0xF000), "MMIO")  == 0, "0xF000 is MMIO");
    CHECK(strcmp(mem_segment_name(0xF100), "Reserved") == 0, "0xF100 is Reserved");
    CHECK(STACK_INIT_SP == 0x2000, "empty stack has SP = 0x2000");
}

static void test_devices(void) {
    mem_init(&mem);
    mmio_write(&mem, MMIO_TIMER_CTRL, 1);
    CHECK(mem.timer_running == 1, "timer: write 1 starts");
    mem.timer_count = 42;
    CHECK(mmio_read(&mem, MMIO_TIMER_COUNT) == 42, "timer: count readable");
    mmio_write(&mem, MMIO_TIMER_CTRL, 0);
    CHECK(mem.timer_running == 0 && mem.timer_count == 0, "timer: write 0 stops and resets");

    mem.capture_output = 1;
    mmio_write(&mem, MMIO_STDOUT, 'H');
    mmio_write(&mem, MMIO_STDOUT, 'i');
    CHECK(mem.output_len == 2 && strcmp(mem.output, "Hi") == 0, "stdout: characters captured");
}

static void test_bus(void) {
    Bus bus;
    mem_init(&mem);
    mem.capture_output = 1;
    bus_init(&bus, &mem);
    CHECK(bus.control == BUS_IDLE && bus.log_count == 0, "bus starts idle");

    bus_write_word(&bus, 0x0004, 0x000C);
    CHECK(mem_read_word(&mem, 0x0004) == 0x000C, "bus write reaches RAM");
    CHECK(bus.control == BUS_WRITE && bus.address == 0x0004 && bus.data == 0x000C &&
          bus.width == 2, "bus latches address, data, control after a write");

    uint16_t v = bus_read_word(&bus, 0x0004);
    CHECK(v == 0x000C && bus.control == BUS_READ && bus.address == 0x0004 &&
          bus.data == 0x000C, "bus latches after a read");

    CHECK(bus_read_byte(&bus, 0x0004) == 0x0C && bus.width == 1, "byte read width 1");
    CHECK(bus.log_count == 3, "three transfers logged");
    CHECK(bus.log[0].control == BUS_WRITE && bus.log[1].control == BUS_READ,
          "log keeps transfer order");

    bus_clear_log(&bus);
    CHECK(bus.log_count == 0 && bus.control == BUS_IDLE, "clear_log starts a new tick");

    bus_write_word(&bus, MMIO_STDOUT, 'A');
    CHECK(mem.output_len == 1 && mem.output[0] == 'A', "bus routes 0xF002 to the STDOUT device");
    CHECK(mem.data[MMIO_STDOUT] == 0, "device write does not land in RAM");

    mem.timer_count = 7;
    CHECK(bus_read_word(&bus, MMIO_TIMER_COUNT) == 7, "bus routes 0xF000 to the timer");
    CHECK(bus.total_transfers == 5, "total transfers counted");
}

int main(void) {
    test_ram();
    test_segments();
    test_devices();
    test_bus();
    return check_summary("test_memory");
}
