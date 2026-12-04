; recursive_multiply.mc - recursive_multiply.asm encoded by hand into Sim16
; machine code (38 bytes)
;
; One 16-bit word per line, written in binary as  opcode(6) mode(2) dst(2) src(6).
; A word after a mode-10 (DIRECT) instruction is its extension word.
; The loader copies the words into RAM at 0x2000, low byte first.
; Everything after ';' is a comment.
;
; opcode mode dst src        addr    hex   instruction          C statement
                           ; main:
  000010 01   00  000110   ; 0x2000  0906  MOV   R0, #6         a = 6
  000010 01   01  000011   ; 0x2002  0943  MOV   R1, #3         b = 3
  011001 10   00  000000   ; 0x2004  6600  CALL  0x200E         multiply(6, 3)
  00100000 00001110        ; 0x2006  200E    extension: address of multiply
  000100 10   00  000000   ; 0x2008  1200  STORE R0, [0x0000]   result = ...
  00000000 00000000        ; 0x200A  0000    extension: address of result
  000001 00   00  000000   ; 0x200C  0400  HALT                 return 0;
                           ; multiply:
  010010 01   01  000000   ; 0x200E  4940  CMP   R1, #0         if (b == 0)
  010100 10   00  000000   ; 0x2010  5200  JZ    0x2022
  00100000 00100010        ; 0x2012  2022    extension: address of base_case
  000101 00   00  000000   ; 0x2014  1400  PUSH  R0             save a
  001011 00   01  000000   ; 0x2016  2C40  DEC   R1             b - 1
  011001 10   00  000000   ; 0x2018  6600  CALL  0x200E         multiply(a, b - 1)
  00100000 00001110        ; 0x201A  200E    extension: address of multiply
  000110 00   01  000000   ; 0x201C  1840  POP   R1             restore a
  000111 00   00  000001   ; 0x201E  1C01  ADD   R0, R1         a + multiply(a, b - 1)
  011010 00   00  000000   ; 0x2020  6800  RET
                           ; base_case:
  000010 01   00  000000   ; 0x2022  0900  MOV   R0, #0         return 0;
  011010 00   00  000000   ; 0x2024  6800  RET
