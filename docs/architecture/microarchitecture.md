# Emu16 microarchitecture

![CPU, bus, and RAM](../figures/cpu_bus_ram.svg)

## Where each block lives in the code

| Block in the diagram | C code |
|---|---|
| CPU (all registers and control state) | `CPU` struct, `include/cpu.h` |
| Control unit and clock | `cpu_tick()`, `cpu_step()`, `src/emulator/cpu.c` |
| Instruction register and decoder | `CPU.ir`, `Decoded`, `decode()` in `cpu.c`; rules from `src/isa_table.c` |
| General-purpose registers R0–R3 | `CPU.registers[4]` |
| Special-purpose registers PC SP MAR MDR FLAGS | `CPU.pc`, `.sp`, `.mar`, `.mdr`, `.flags` |
| ALU | `alu_compute()`, `src/emulator/alu.c`; last operation latched in `CPU.alu` (`ALUState`) |
| Bus (address, data, control) | `Bus` struct, `bus_read_word()`, `bus_write_word()`, `src/emulator/bus.c` |
| RAM | `Memory.data[65536]`, `src/emulator/memory.c` |
| Devices (MMIO) | `mmio_read()`, `mmio_write()`, `memory.c` |
| Loader | `loader_load_file()`, `src/emulator/loader.c` |

## Clock: one phase per tick

![Fetch, decode, execute](../figures/clock_cycle.svg)

| Tick | Phase | Register transfers |
|---|---|---|
| 1 | FETCH | MAR ← PC; MDR ← RAM[MAR] (bus READ); IR ← MDR; PC ← PC + 2 |
| 2 | DECODE | split IR into opcode, mode, dst, src; check them against the ISA table; if mode = DIRECT: MAR ← PC, MDR ← RAM[MAR] (bus READ), ext ← MDR, PC ← PC + 2 |
| 3 | EXECUTE | read the operand, run the ALU, write a register or RAM (bus READ/WRITE), branch, push or pop |

Every memory access goes over the bus through MAR (address) and MDR (data). The bus records each transfer so the step display can show what moved during a tick.

## Calling convention used by the examples

| Item | Rule |
|---|---|
| Argument | R0 |
| Return value | R0 |
| `CALL label` | push the return address (address after the CALL), then PC ← label |
| `RET` | pop the return address into PC |
| Saving values | a function `PUSH`es what it needs to keep across a call and `POP`s it afterwards |

The recursive multiply example passes a in R0 and b in R1. Before calling itself a level saves a with `PUSH R0`, so each recursion level adds 4 bytes to the stack: a return address and a saved a.
