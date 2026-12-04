# CPU Design examples

| Program | Written in | Files | Result in RAM |
|---|---|---|---|
| Add two numbers | C, translated by hand | `add.c` → `add.asm` → `add.mc` | `sum` at 0x0004 = 12 |
| Multiply two numbers | C, translated by hand | `multiply.c` → `multiply.asm` → `multiply.mc` | `product` at 0x0004 = 42 (ASCII `*`) |
| 8² | Sim16 assembly directly | `power.asm` → `power.mc` | `result` at 0x0000 = 64 (ASCII `@`) |

- `.c`: the original program. Globals `a`, `b` and the result live in the Data segment at 0x0000, 0x0002 and 0x0004.
- `.asm`: the hand translation. Each line notes the C statement it implements.
- `.mc`: the hand encoding into binary machine code, one 16-bit word per line (`opcode mode dst src`). The emulator loads these words into RAM at 0x2000.

## C to assembly: add

| C statement | Sim16 assembly | Machine code (binary) |
|---|---|---|
| `a = 5;` | `MOV R0, #5` | `000010 01 00 000101` |
| | `STORE R0, [0x0000]` | `000100 10 00 000000` + `0000000000000000` |
| `b = 7;` | `MOV R0, #7` | `000010 01 00 000111` |
| | `STORE R0, [0x0002]` | `000100 10 00 000000` + `0000000000000010` |
| `sum = a + b;` | `LOAD R0, [0x0000]` | `000011 10 00 000000` + `0000000000000000` |
| | `LOAD R1, [0x0002]` | `000011 10 01 000000` + `0000000000000010` |
| | `ADD R0, R1` | `000111 00 00 000001` |
| | `STORE R0, [0x0004]` | `000100 10 00 000000` + `0000000000000100` |
| `return 0;` | `HALT` | `000001 00 00 000000` |

`multiply` is the same with `MOV R0, #6` (`000010 01 00 000110`) and `MUL R0, R1` (`001001 00 00 000001`) in place of `ADD`.

## Run

From the project root, after `make`:

```bash
./bin/sim16 step examples/cpu_design/add.mc --ram 0x0000:6 \
    --name 0x0000=a --name 0x0002=b --name 0x0004=sum
./bin/sim16 step examples/cpu_design/multiply.mc --ram 0x0000:6 --name 0x0004=product
./bin/sim16 step examples/cpu_design/power.mc --ram 0x0000:2 --name 0x0000=result
```

`make demo` writes these to `output/add-steps.txt`, `output/multiply-steps.txt` and `output/power-steps.txt`.

To check a hand encoding against the assembler:

```bash
./bin/sim16asm -l examples/cpu_design/add.asm build/add.bin
```
