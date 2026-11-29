# Emu16 instruction set

The tables below match `./bin/emu16 isa`. The ISA is defined in one place in the code: the table in `src/isa_table.c`. The assembler, the CPU decoder, and the disassembler all read it.

![Instruction format](figures/instruction_format.svg)

## Instruction word

| Bits | 15–10 | 9–8 | 7–6 | 5–0 |
|---|---|---|---|---|
| Field | opcode | mode | dst (Rd) | src (Rs) or 6-bit signed immediate |

- Words are 16 bits and stored **little endian**: the low byte is at the lower address.
- A second 16-bit **extension word** follows only when mode = `10` (DIRECT). It holds a data address, a jump or call target, a device port, or a 16-bit constant (`MOVW`).
- Registers: `00` = R0, `01` = R1, `10` = R2, `11` = R3.

## Addressing modes

| Bits | Mode | Source operand | Example |
|---|---|---|---|
| `00` | REG | register R[src] | `ADD R0, R1` |
| `01` | IMM | src as a signed constant −32..31 | `MOV R0, #5` |
| `10` | DIRECT | extension word | `LOAD R0, [0x0004]` |
| `11` | INDIRECT | RAM[R[src]] | `STORE R0, [R3]` |

## Opcodes

| Binary | Hex | Mnemonic | Syntax | Operation | Flags changed | Example | Encoded (opcode mode dst src) | Word | Ext. |
|---|---|---|---|---|---|---|---|---|---|
| `000000` | 0x00 | NOP | `NOP` | no operation | unchanged | `NOP` | `000000 00 00 000000` | 0x0000 | – |
| `000001` | 0x01 | HALT | `HALT` | stop the CPU clock | unchanged | `HALT` | `000001 00 00 000000` | 0x0400 | – |
| `000010` | 0x02 | MOV | `MOV Rd, Rs\|#imm6` | Rd ← Rs or imm6 | unchanged | `MOV R0, #5` | `000010 01 00 000101` | 0x0905 | – |
| `000011` | 0x03 | LOAD | `LOAD Rd, [addr]\|[Rs]` | Rd ← RAM[addr] or RAM[Rs] | unchanged | `LOAD R0, [0x0000]` | `000011 10 00 000000` | 0x0E00 | 0x0000 |
| `000100` | 0x04 | STORE | `STORE Rd, [addr]\|[Rs]` | RAM[addr] or RAM[Rs] ← Rd | unchanged | `STORE R0, [0x0004]` | `000100 10 00 000000` | 0x1200 | 0x0004 |
| `000101` | 0x05 | PUSH | `PUSH Rd` | SP ← SP−2; RAM[SP] ← Rd | unchanged | `PUSH R0` | `000101 00 00 000000` | 0x1400 | – |
| `000110` | 0x06 | POP | `POP Rd` | Rd ← RAM[SP]; SP ← SP+2 | unchanged | `POP R1` | `000110 00 01 000000` | 0x1840 | – |
| `000111` | 0x07 | ADD | `ADD Rd, src` | Rd ← Rd + src | Z N C V | `ADD R0, R1` | `000111 00 00 000001` | 0x1C01 | – |
| `001000` | 0x08 | SUB | `SUB Rd, src` | Rd ← Rd − src | Z N C V | `SUB R0, #1` | `001000 01 00 000001` | 0x2101 | – |
| `001001` | 0x09 | MUL | `MUL Rd, src` | Rd ← Rd × src (low 16 bits) | Z N C, V=0 | `MUL R0, R1` | `001001 00 00 000001` | 0x2401 | – |
| `001010` | 0x0A | INC | `INC Rd` | Rd ← Rd + 1 | Z N C V | `INC R1` | `001010 00 01 000000` | 0x2840 | – |
| `001011` | 0x0B | DEC | `DEC Rd` | Rd ← Rd − 1 | Z N C V | `DEC R1` | `001011 00 01 000000` | 0x2C40 | – |
| `001100` | 0x0C | AND | `AND Rd, src` | Rd ← Rd AND src | Z N, C=V=0 | `AND R0, R1` | `001100 00 00 000001` | 0x3001 | – |
| `001101` | 0x0D | OR | `OR Rd, src` | Rd ← Rd OR src | Z N, C=V=0 | `OR R0, R1` | `001101 00 00 000001` | 0x3401 | – |
| `001110` | 0x0E | XOR | `XOR Rd, src` | Rd ← Rd XOR src | Z N, C=V=0 | `XOR R0, R0` | `001110 00 00 000000` | 0x3800 | – |
| `001111` | 0x0F | NOT | `NOT Rd` | Rd ← NOT Rd | Z N, C=V=0 | `NOT R0` | `001111 00 00 000000` | 0x3C00 | – |
| `010000` | 0x10 | SHL | `SHL Rd, #0..15` | Rd ← Rd << imm | Z N C, V=0 | `SHL R0, #2` | `010000 01 00 000010` | 0x4102 | – |
| `010001` | 0x11 | SHR | `SHR Rd, #0..15` | Rd ← Rd >> imm (logical) | Z N C, V=0 | `SHR R0, #1` | `010001 01 00 000001` | 0x4501 | – |
| `010010` | 0x12 | CMP | `CMP Rd, src` | FLAGS ← Rd − src (Rd unchanged) | Z N C V | `CMP R0, #2` | `010010 01 00 000010` | 0x4902 | – |
| `010011` | 0x13 | JMP | `JMP label` | PC ← addr | unchanged | `JMP 0x2008` | `010011 10 00 000000` | 0x4E00 | 0x2008 |
| `010100` | 0x14 | JZ | `JZ label` | if Z=1: PC ← addr | unchanged | `JZ 0x2020` | `010100 10 00 000000` | 0x5200 | 0x2020 |
| `010101` | 0x15 | JNZ | `JNZ label` | if Z=0: PC ← addr | unchanged | `JNZ 0x2006` | `010101 10 00 000000` | 0x5600 | 0x2006 |
| `010110` | 0x16 | JL | `JL label` | if N≠V (signed <): PC ← addr | unchanged | `JL 0x2020` | `010110 10 00 000000` | 0x5A00 | 0x2020 |
| `010111` | 0x17 | JGE | `JGE label` | if N=V (signed ≥): PC ← addr | unchanged | `JGE 0x2020` | `010111 10 00 000000` | 0x5E00 | 0x2020 |
| `011000` | 0x18 | JC | `JC label` | if C=1: PC ← addr | unchanged | `JC 0x2020` | `011000 10 00 000000` | 0x6200 | 0x2020 |
| `011001` | 0x19 | CALL | `CALL label` | push return address; PC ← addr | unchanged | `CALL 0x200C` | `011001 10 00 000000` | 0x6600 | 0x200C |
| `011010` | 0x1A | RET | `RET` | PC ← pop return address | unchanged | `RET` | `011010 00 00 000000` | 0x6800 | – |
| `011011` | 0x1B | IN | `IN Rd, [port]` | Rd ← device[port] | unchanged | `IN R0, [0xF000]` | `011011 10 00 000000` | 0x6E00 | 0xF000 |
| `011100` | 0x1C | OUT | `OUT Rd, [port]` | device[port] ← Rd | unchanged | `OUT R0, [0xF002]` | `011100 10 00 000000` | 0x7200 | 0xF002 |
| `011101` | 0x1D | LOADB | `LOADB Rd, [Rs]` | Rd ← byte RAM[Rs] (zero-extended) | unchanged | `LOADB R0, [R3]` | `011101 11 00 000011` | 0x7703 | – |
| `011110` | 0x1E | MOVW | `MOVW Rd, #imm16\|label` | Rd ← imm16 (extension word) | unchanged | `MOVW R3, #0x2004` | `011110 10 11 000000` | 0x7AC0 | 0x2004 |

`src` in ADD, SUB, MUL, AND, OR, XOR and CMP may use any of the four modes. Opcodes `0x1F`–`0x3F` are undefined; the CPU stops with a fault if it decodes one.

## FLAGS

Only ALU instructions (ADD SUB MUL INC DEC AND OR XOR NOT SHL SHR CMP) change FLAGS. The "Flags changed" column above lists what each one writes: "Z N C, V=0" means V is cleared; "unchanged" means FLAGS keep their old value.

| Bit | Flag | Set when |
|---|---|---|
| 0 | Z | result is 0 |
| 1 | N | bit 15 of the result is 1 |
| 2 | C | carry out of ADD/INC; borrow in SUB/DEC/CMP; MUL result over 16 bits; last bit shifted out by SHL/SHR |
| 3 | V | signed overflow in ADD/INC/SUB/DEC/CMP |

## Faults

The CPU stops and `emu16` exits with status 1, printing the address and text of the faulting instruction (for example `STOPPED (CPU fault): 0x2002 SHL R0, #20: shift amount outside 0..15`), on: an undefined opcode, a mode the instruction does not allow, a shift amount outside 0..15, `IN`/`OUT` outside `0xF000–0xF0FF`, stack overflow (below `0x1000`), stack underflow (`POP`/`RET` on an empty stack), or more than `--max-instructions` instructions (default 100000).
