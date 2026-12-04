; multiply.asm - hand translation of multiply.c into Sim16 assembly
;
; Globals in the Data segment:  a = [0x0000]  b = [0x0002]  product = [0x0004]
; The printf call is not translated; the result stays in RAM at 0x0004.
; Result: product = 42 (ASCII '*')

        MOV   R0, #6            ; a = 6;
        STORE R0, [0x0000]
        MOV   R0, #7            ; b = 7;
        STORE R0, [0x0002]
        LOAD  R0, [0x0000]      ; product = a * b;   R0 = a
        LOAD  R1, [0x0002]      ;                    R1 = b
        MUL   R0, R1            ;                    R0 = a * b
        STORE R0, [0x0004]      ;                    product = R0
        HALT                    ; return 0;
