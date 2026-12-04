; power.asm - 8 to the power 2, written directly in Sim16 assembly
;
; Registers:  R0 = base   R1 = exponent (loop counter)   R2 = result
; RAM:        [0x0000] = result, updated after every multiplication
; Result: 8^2 = 64 (ASCII '@')

        MOV   R0, #8            ; base = 8
        MOV   R1, #2            ; exponent = 2
        MOV   R2, #1            ; result = 1
loop:
        MUL   R2, R0            ; result = result * base
        STORE R2, [0x0000]      ; RAM[0x0000] = result
        DEC   R1                ; exponent = exponent - 1  (sets Z when it reaches 0)
        JNZ   loop              ; repeat while exponent != 0
        HALT
