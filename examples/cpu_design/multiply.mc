; multiply.mc - multiply.asm encoded by hand into Sim16 machine code
;
; One 16-bit word per line, written in binary as  opcode(6) mode(2) dst(2) src(6).
; A word after a mode-10 (DIRECT) instruction is its extension word.
; The loader copies the words into RAM at 0x2000, low byte first.
; Everything after ';' is a comment.
;
; opcode mode dst src        addr    hex   instruction          C statement
  000010 01   00  000110   ; 0x2000  0906  MOV   R0, #6         a = 6;
  000100 10   00  000000   ; 0x2002  1200  STORE R0, [0x0000]
  00000000 00000000        ; 0x2004  0000    extension: address of a
  000010 01   00  000111   ; 0x2006  0907  MOV   R0, #7         b = 7;
  000100 10   00  000000   ; 0x2008  1200  STORE R0, [0x0002]
  00000000 00000010        ; 0x200A  0002    extension: address of b
  000011 10   00  000000   ; 0x200C  0E00  LOAD  R0, [0x0000]   product = a * b;
  00000000 00000000        ; 0x200E  0000    extension: address of a
  000011 10   01  000000   ; 0x2010  0E40  LOAD  R1, [0x0002]
  00000000 00000010        ; 0x2012  0002    extension: address of b
  001001 00   00  000001   ; 0x2014  2401  MUL   R0, R1
  000100 10   00  000000   ; 0x2016  1200  STORE R0, [0x0004]
  00000000 00000100        ; 0x2018  0004    extension: address of product
  000001 00   00  000000   ; 0x201A  0400  HALT                 return 0;
