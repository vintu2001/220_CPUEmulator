; recursive_multiply.asm - hand translation of main.c + recursive_multiply.c
;
; Calling convention: a in R0, b in R1; the return value comes back in R0.
; Global:             result = [0x0000] in the Data segment
; The printf call is not translated.
; Result: result = multiply(6, 3) = 18

main:                           ; int main(void)
        MOV   R0, #6            ;   a = 6
        MOV   R1, #3            ;   b = 3
        CALL  multiply          ;   multiply(6, 3)
        STORE R0, [0x0000]      ;   result = return value
        HALT                    ;   return 0;

multiply:                       ; int multiply(int a, int b)
        CMP   R1, #0            ;   if (b == 0)
        JZ    base_case
        PUSH  R0                ;   save a; the call below overwrites R0
        DEC   R1                ;   b - 1
        CALL  multiply          ;   R0 = multiply(a, b - 1)
        POP   R1                ;   R1 = saved a
        ADD   R0, R1            ;   R0 = multiply(a, b - 1) + a
        RET                     ;   return a + multiply(a, b - 1);

base_case:
        MOV   R0, #0            ;   return 0;
        RET
