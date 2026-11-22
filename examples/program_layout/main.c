/*
 * main.c - calls the recursive multiply function.
 *
 * `result` is a global variable, so it lives in the Data segment
 * (address 0x0000 in the Emu16 translation, recursive_multiply.asm).
 *
 * Build and run on the host:
 *     cc -std=c11 -o multiply main.c recursive_multiply.c && ./multiply
 */
#include <stdio.h>

int multiply(int a, int b);

int result;

int main(void)
{
    result = multiply(6, 3);

    printf("recursive multiply: 6 x 3 = %d\n", result);   /* printing is not translated */
    return 0;
}
