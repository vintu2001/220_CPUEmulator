# Sim16: a 16-bit CPU simulated in C

Sim16 (CMPE 220 project, repository `220_Sim16`) is a CPU of our own design, simulated in software. It has its own instruction set (31 instructions, 16-bit words), a bus between the CPU and a 64 KiB RAM, and a clock that runs every instruction as three ticks: FETCH, DECODE, EXECUTE. After every instruction the simulator prints the CPU registers, the ALU, and a block of RAM in hex, binary, and ASCII.

All code is C11. The only tools needed are a C compiler and `make`.

| Assignment | What to run | Output file |
|---|---|---|
| CPU Design: add two numbers (C → hand translation → hand-encoded binary) | `make demo` | `output/add-steps.txt` |
| CPU Design: multiply two numbers (C → hand translation → hand-encoded binary) | `make demo` | `output/multiply-steps.txt` |
| CPU Design: 8² written directly in assembly | `make demo` | `output/power-steps.txt` |
| CPU Design: instruction set with binary codes | `make demo` | `output/isa.txt` |
| Program Layout: recursive multiply (6 × 3 by repeated addition), four segments at load, at every call, at the end | `make demo` | `output/recursive_multiply-layout.txt` |

---

## 1. Build and run

Requirements: a C11 compiler (`cc`, `gcc`, or `clang`) and `make`, on macOS or Linux. Nothing else.

Get the code from the submission zip or from GitHub:

```bash
unzip 220_Sim16.zip                                   # or:
git clone https://github.com/vintu2001/220_Sim16.git
cd 220_Sim16
make            # builds bin/sim16 (simulator) and bin/sim16asm (assembler)
make test       # runs all tests; ends with "ALL TESTS PASSED"
make demo       # writes every assignment output to output/
```

To use a specific compiler: `make CC=gcc` or `make CC=clang` (the same for `test` and `demo`).

`make demo` prints the commands it runs and then:

```
Wrote output/: isa.txt, add-steps.txt, multiply-steps.txt, power-steps.txt,
recursive_multiply-layout.txt, c-programs.txt, and *-listing.txt
```

Open the `output/*.txt` files in any text editor. Use a monospaced font and a window at least 110 characters wide so the columns line up.

## 2. What the output files show

| File | Contents |
|---|---|
| `output/isa.txt` | Instruction format, addressing modes, every opcode in binary and hex, an encoded example of each instruction, the FLAGS bits |
| `output/add-steps.txt` | The add program loaded into RAM as binary, then for each of its 9 instructions: the three clock ticks, the registers, the ALU, and the RAM block |
| `output/multiply-steps.txt` | The same for multiply |
| `output/power-steps.txt` | The same for 8² (12 instructions) |
| `output/recursive_multiply-layout.txt` | The decoded executable, the four-segment memory map, and the Data, Heap, Stack and Code segments after loading, after each of the 4 calls, and at the end |
| `output/c-programs.txt` | What the original C programs print when compiled for your computer: `sum = 12`, `product = 42`, `6 x 3 = 18` |
| `output/*-listing.txt` | Assembler listings (address, word, binary fields, source line), used to check the hand encoding |

### Reading a step

```
STEP 7   instruction at 0x2014: ADD R0, R1
  clock  19  FETCH    MAR <- PC = 0x2014; bus READ [0x2014] -> MDR = 0x1C01; IR <- MDR
                      PC <- PC + 2 = 0x2016
  clock  20  DECODE   IR 000111 00 00 000001 -> ADD, mode REG, dst R0, src R1
  clock  21  EXECUTE  ALU ADD(5, 7) = 12; R0 <- 0x000C; FLAGS <- Z=0 N=0 C=0 V=0

  SPR  PC=0x2016*  SP=0x2000   IR=0x1C01*  MAR=0x2014*  MDR=0x1C01*  FLAGS Z=0 N=0 C=0 V=0
  GPR  R0=0x000C*  00000000 00001100  (12)
       R1=0x0007   00000000 00000111  (7)
       ...
  ALU  ADD  A=0x0005 (5)  B=0x0007 (7)  result=0x000C (12)  flags Z=0 N=0 C=0 V=0

  RAM block (* = changed by this step)
    Seg    Addr    Hex    Binary             ASCII  Word    Decimal  Meaning
    Data   0x0000  05 00  00000101 00000000  ..     0x0005        5  a
    Data   0x0002  07 00  00000111 00000000  ..     0x0007        7  b
    Data   0x0004  00 00  00000000 00000000  ..     0x0000        0  sum
    ...
    Code   0x2014  01 1C  00000001 00011100  ..     0x1C01     7169  ADD R0, R1
    Code   0x2016  00 12  00000000 00010010  ..     0x1200     4608  STORE R0, [0x0004]   <- PC (next fetch)
```

- **SPR** are the special-purpose registers and **GPR** the general-purpose registers. `*` marks a value this step changed.
- Each RAM row is one 16-bit word: its two bytes in hex, in binary, and as ASCII (`.` = not printable). Words are little endian, so the low byte comes first.
- In the next step, `STORE R0, [0x0004]` writes 12 to `sum`, and that row gets a `*`.

## 3. Commands

```
./bin/sim16 isa                       instruction set with binary codes
./bin/sim16 run    <program> [opts]   run to HALT, print the final CPU and RAM
./bin/sim16 step   <program> [opts]   every clock tick + CPU and RAM after every instruction
./bin/sim16 debug  <program> [opts]   like step, but waits for Enter after each instruction
./bin/sim16 layout <program> [opts]   four segments at load, after every CALL, and at the end

./bin/sim16asm [-l] <source.asm> <output.bin>   assemble; -l prints a listing
```

`<program>` is either a hand-encoded `.mc` file or a `.bin` file made by `sim16asm`.

| Option | Meaning |
|---|---|
| `--ram ADDR:LEN` | RAM window to show, e.g. `--ram 0x0000:6`. Repeatable. Default `0x0000:16`. The Code segment and the used part of the stack are always shown. |
| `--name ADDR=LABEL` | Label a word, e.g. `--name 0x0004=sum`. Repeatable. |
| `--ticks` | `step`: also print the full CPU state after every clock tick |
| `--call NAME` | `layout`: function name used in snapshot titles and stack labels, e.g. `multiply` |
| `--args N` | `layout`: the function takes N arguments in R0..R3 (default 1), shown as `multiply(6, 2)` |
| `--max-instructions N` | Stop with a fault after N instructions (default 100000; 0 = no limit) |

Examples:

```bash
./bin/sim16 step examples/cpu_design/add.mc --ram 0x0000:6 --name 0x0004=sum
./bin/sim16 debug examples/cpu_design/power.mc --ram 0x0000:2
./bin/sim16 layout examples/program_layout/recursive_multiply.mc --call multiply --args 2 --name 0x0000=result

mkdir -p build
./bin/sim16asm -l examples/cpu_design/multiply.asm build/multiply.bin
./bin/sim16 step build/multiply.bin --ram 0x0000:6
```

Exit status: `sim16` returns 0 when the program reaches `HALT` and 1 on a CPU fault (undefined opcode, bad mode, stack overflow or underflow, instruction limit) or a load error. A fault names the instruction that caused it, e.g. `STOPPED (CPU fault): 0x2002 SHL R0, #20: shift amount outside 0..15`. `sim16asm` returns 1 and prints `file:line: error: ...` for invalid source.

## 4. How a C program becomes machine code in RAM

Each example has three versions:

1. **`add.c`**: the C original. `make demo` also compiles it for your computer and saves what it prints in `output/c-programs.txt`.
2. **`add.asm`**: our hand translation into Sim16 assembly. Each line notes the C statement it implements.
3. **`add.mc`**: our hand encoding of that assembly into binary machine code, one 16-bit word per line:

   ```
   ; opcode mode dst src        addr    hex   instruction          C statement
     000010 01   00  000101   ; 0x2000  0905  MOV   R0, #5         a = 5;
     000100 10   00  000000   ; 0x2002  1200  STORE R0, [0x0000]
     00000000 00000000        ; 0x2004  0000    extension: address of a
   ```

`sim16` loads the `.mc` words into RAM at `0x2000` (low byte first) and runs them. `make test` assembles each `.asm` with `sim16asm` and checks that the result matches the hand-encoded `.mc` byte for byte.

The `printf` calls are not translated. The assembly versions leave their results in the Data segment, where the RAM block shows them.

## 5. Memory checks (optional, for the team)

| Command | What it does |
|---|---|
| `make sanitize` | rebuilds with AddressSanitizer and UndefinedBehaviorSanitizer, runs all tests and the demo, stops on any memory error. Use on Linux. (On macOS 26 the Apple clang ASan runtime hangs before `main` starts, a toolchain problem, so use the next command.) |
| `make docker-check` | runs everything in a Linux container (`gcc:14`): GCC build and tests, `make sanitize`, Valgrind on every program, and `make distcheck`. Needs Docker. |

## 6. Design summary

![CPU, bus and RAM](docs/figures/cpu_bus_ram.svg)

| Part | Design |
|---|---|
| Registers | R0–R3 (general purpose); PC, SP, IR, MAR, MDR, FLAGS (special purpose); all 16 bits |
| Instruction word | opcode [15:10], mode [9:8], dst [7:6], src/imm [5:0]; mode 10 adds an extension word |
| Addressing modes | register, 6-bit immediate, direct (extension word), register indirect |
| Clock | 3 ticks per instruction: FETCH, DECODE, EXECUTE |
| Bus | 16-bit address, 16-bit data, READ/WRITE control; routes 0xF000–0xF0FF to devices |
| Memory | Data 0x0000, Heap 0x0800, Stack 0x1000–0x1FFF, Code 0x2000; little endian |
| Stack | grows toward lower addresses; SP = 0x2000 when empty |

Details: [docs/ISA.md](docs/ISA.md), [docs/memory_map.md](docs/memory_map.md), [docs/architecture/microarchitecture.md](docs/architecture/microarchitecture.md).

## 7. Files

```
README.md                  this file
Makefile                   build, test, demo, dist
include/                   headers: isa.h (encoding + memory map), isa_table.h, cpu.h, alu.h,
                           bus.h, memory.h, loader.h, display.h, views.h, assembler.h
src/isa_table.c            the instruction set table, shared by the CPU and the assembler
src/main.c                 sim16 command line
src/emulator/cpu.c         clock, fetch, decode, execute, stack
src/emulator/alu.c         ALU operations and flags
src/emulator/bus.c         bus signals, address decoding, transfer log
src/emulator/memory.c      RAM and devices
src/emulator/loader.c      loads .bin and hand-encoded .mc files
src/emulator/display.c     register, ALU, and RAM formatting
src/emulator/views.c       the isa, run, step, and layout commands
src/assembler/             lexer.c, assembler.c (two passes), asm_main.c (sim16asm)
examples/cpu_design/       add.c/.asm/.mc, multiply.c/.asm/.mc, power.asm/.mc
examples/program_layout/   main.c, recursive_multiply.c/.asm/.mc
tests/                     unit and end-to-end tests (make test)
docs/                      ISA, memory map, microarchitecture, figures (SVG)
```

## 8. Team

| Member | Contribution |
|---|---|
| Vineet Malewar | Designed the Sim16 ISA: instruction format, opcodes, addressing modes, binary encoding table (`isa.h`, `isa_table.c`). Built the CPU core with the FETCH/DECODE/EXECUTE clock and the ALU with its flags (`cpu.c`, `alu.c`) and their tests. Wrote and hand-encoded the multiply and 8² examples. |
| Maitreya Patankar | Built the bus (`bus.c`) and the RAM with its four segments (`memory.c`). Wrote the register, ALU and RAM display in hex, binary and ASCII (`display.c`) and the step and Program Layout views (`views.c`), with their tests. Wrote and hand-encoded the recursive multiply example. |
| Samved Sandeep Joshi | Wrote the two-pass assembler (`lexer.c`, `assembler.c`), the `.mc` loader (`loader.c`) and the `sim16` command line (`main.c`). Wrote the add example, the assembler and end-to-end tests, this README, and the Makefile. |
