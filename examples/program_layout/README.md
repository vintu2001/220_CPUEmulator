# Program Layout example: recursive multiplication

| File | Contents |
|---|---|
| `main.c` | `main` calls `multiply(6, 3)` and stores the answer in the global `result` |
| `recursive_multiply.c` | recursive `multiply(a, b)`: returns 0 when `b == 0`, otherwise `a + multiply(a, b - 1)` |
| `recursive_multiply.asm` | hand translation of both files into Sim16 assembly |
| `recursive_multiply.mc` | hand encoding of `recursive_multiply.asm` into binary machine code (38 bytes) |

`multiply(6, 3) = 6 + multiply(6, 2) = 6 + 6 + multiply(6, 1) = 6 + 6 + 6 + multiply(6, 0) = 18`

## C to assembly

| C | Sim16 assembly | Address |
|---|---|---|
| `result = multiply(6, 3);` | `MOV R0, #6` / `MOV R1, #3` / `CALL multiply` / `STORE R0, [0x0000]` | 0x2000–0x200B |
| `return 0;` (end of `main`) | `HALT` | 0x200C |
| `if (b == 0)` | `CMP R1, #0` / `JZ base_case` | 0x200E–0x2013 |
| `return a + multiply(a, b - 1);` | `PUSH R0` / `DEC R1` / `CALL multiply` / `POP R1` / `ADD R0, R1` / `RET` | 0x2014–0x2021 |
| `return 0;` (base case) | `MOV R0, #0` / `RET` | 0x2022–0x2025 |

a is passed in R0 and b in R1; the return value comes back in R0. `printf` is not translated (the assignment lets us leave out printing).

## Where things are in memory

| Segment | Contents for this program |
|---|---|
| Code `0x2000` | the 38-byte executable |
| Data `0x0000` | `result`: 0 until the end, then 18 |
| Heap `0x0800` | unused (no `malloc`) |
| Stack `0x1000–0x1FFF` | each call adds a return address (CALL) and a saved a (PUSH R0): 4 bytes per level; deepest SP = 0x1FF2 |

## Run

From the project root, after `make`:

```bash
./bin/sim16 layout examples/program_layout/recursive_multiply.mc --call multiply --args 2 --name 0x0000=result
```

The output has 6 snapshots of all four segments: after loading, after each of the 4 `CALL`s (`multiply(6, 3)` down to `multiply(6, 0)`), and after `HALT`. `make demo` writes it to `output/recursive_multiply-layout.txt`.

To step through every instruction instead (33 instructions):

```bash
./bin/sim16 step examples/program_layout/recursive_multiply.mc --ram 0x0000:2 --name 0x0000=result
```

To build the C original on your computer:

```bash
mkdir -p build
cc -std=c11 -o build/recursive_multiply examples/program_layout/main.c examples/program_layout/recursive_multiply.c
./build/recursive_multiply      # prints: recursive multiply: 6 x 3 = 18
```
