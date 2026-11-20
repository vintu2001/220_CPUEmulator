/*
 * add.c - add two numbers.
 *
 * This is the C original. add.asm is its hand translation into Emu16
 * assembly, and add.mc is that assembly hand-encoded into binary
 * machine code. The three global variables live in the Data segment:
 *
 *     a   at 0x0000      b   at 0x0002      sum at 0x0004
 *
 * Build and run on the host:  cc -std=c11 -o add add.c && ./add
 */
#include <stdio.h>

int a, b, sum;

int main(void)
{
    a   = 5;
    b   = 7;
    sum = a + b;

    printf("add:      a = %d, b = %d, sum = %d\n", a, b, sum);   /* not translated */
    return 0;
}
