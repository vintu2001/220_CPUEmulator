# Sim16 memory map

64 KiB address space, byte addressed, 16-bit words stored little endian. Defined in `include/isa.h`.

![Memory layout](figures/memory_layout.svg)

| Segment | Addresses | Size | Holds |
|---|---|---|---|
| Data | `0x0000–0x07FF` | 2 KiB | global variables |
| Heap | `0x0800–0x0FFF` | 2 KiB | dynamic memory (unused by the examples) |
| Stack | `0x1000–0x1FFF` | 4 KiB | return addresses and saved registers; grows toward lower addresses |
| Code | `0x2000–0xEFFF` | 52 KiB | the program; the loader copies it to `0x2000` |
| MMIO | `0xF000–0xF0FF` | 256 B | device registers; not a program segment |
| Reserved | `0xF100–0xFFFF` | | unused |

## Reset state

- `PC = 0x2000`: the first instruction is fetched from the start of Code.
- `SP = 0x2000`: the stack is empty. SP always points at the top (most recently pushed) word, so `PUSH` first does `SP ← SP − 2` and then writes. The first word lands on `0x1FFE–0x1FFF`. Every stack word is aligned to an even address.

## Devices

The bus sends any address in `0xF000–0xF0FF` to a device instead of RAM.

| Address | Device | Access |
|---|---|---|
| `0xF000` | timer count (one tick per instruction while running) | `IN` |
| `0xF001` | timer control: 1 starts, 0 stops and resets | `OUT` |
| `0xF002` | STDOUT: prints the low byte as a character | `OUT` |
| `0xF003` | STDIN: reads one character | `IN` |
