; add.asm - hand translation of add.c into Emu16 assembly
;
; Globals in the Data segment:  a = [0x0000]  b = [0x0002]  sum = [0x0004]
; The printf call is not translated; the result stays in RAM at 0x0004.
; Result: sum = 12

        MOV   R0, #5            ; a = 5;
        STORE R0, [0x0000]
        MOV   R0, #7            ; b = 7;
        STORE R0, [0x0002]
        LOAD  R0, [0x0000]      ; sum = a + b;   R0 = a
        LOAD  R1, [0x0002]      ;                R1 = b
        ADD   R0, R1            ;                R0 = a + b
        STORE R0, [0x0004]      ;                sum = R0
        HALT                    ; return 0;
