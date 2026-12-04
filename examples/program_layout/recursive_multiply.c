/*
 * recursive_multiply.c - multiply by repeated addition, recursively.
 *
 *     multiply(6, 3) = 6 + multiply(6, 2)
 *                    = 6 + 6 + multiply(6, 1)
 *                    = 6 + 6 + 6 + multiply(6, 0)
 *                    = 6 + 6 + 6 + 0 = 18
 *
 * In the Sim16 translation (recursive_multiply.asm) a arrives in R0,
 * b in R1, and the return value leaves in R0. Each call that recurses
 * saves a on the stack (PUSH R0) and CALL saves the return address, so
 * every level of recursion adds two words (4 bytes) to the stack.
 */
int multiply(int a, int b)
{
    if (b == 0)
        return 0;

    return a + multiply(a, b - 1);
}
