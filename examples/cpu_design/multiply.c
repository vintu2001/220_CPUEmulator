/*
 * multiply.c - multiply two numbers.
 *
 * This is the C original. multiply.asm is its hand translation into
 * Emu16 assembly, and multiply.mc is that assembly hand-encoded into
 * binary machine code. The three global variables live in the Data
 * segment:
 *
 *     a   at 0x0000      b   at 0x0002      product at 0x0004
 *
 * Build and run on the host:  cc -std=c11 -o multiply multiply.c && ./multiply
 */
#include <stdio.h>

int a, b, product;

int main(void)
{
    a       = 6;
    b       = 7;
    product = a * b;

    printf("multiply: a = %d, b = %d, product = %d\n", a, b, product);   /* not translated */
    return 0;
}
