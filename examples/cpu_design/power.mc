; power.mc - power.asm encoded by hand into Emu16 machine code
;
; One 16-bit word per line, written in binary as  opcode(6) mode(2) dst(2) src(6).
; A word after a mode-10 (DIRECT) instruction is its extension word.
; The loader copies the words into RAM at 0x2000, low byte first.
; Everything after ';' is a comment.
;
; opcode mode dst src        addr    hex   instruction
  000010 01   00  001000   ; 0x2000  0908  MOV   R0, #8         base = 8
  000010 01   01  000010   ; 0x2002  0942  MOV   R1, #2         exponent = 2
  000010 01   10  000001   ; 0x2004  0981  MOV   R2, #1         result = 1
  001001 00   10  000000   ; 0x2006  2480  MUL   R2, R0         loop: result *= base
  000100 10   10  000000   ; 0x2008  1280  STORE R2, [0x0000]
  00000000 00000000        ; 0x200A  0000    extension: address of result
  001011 00   01  000000   ; 0x200C  2C40  DEC   R1
  010101 10   00  000000   ; 0x200E  5600  JNZ   0x2006         back to loop
  00100000 00000110        ; 0x2010  2006    extension: jump target (loop)
  000001 00   00  000000   ; 0x2012  0400  HALT
