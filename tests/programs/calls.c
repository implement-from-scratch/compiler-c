// Six arguments, char parameters, and calls nested inside arguments.
int printf(char *fmt, ...);

int six(int a, int b, int c, int d, int e, int f)
{
    return a * 100000 + b * 10000 + c * 1000 + d * 100 + e * 10 + f;
}

char next_char(char c, int step)
{
    return c + step;
}

int add(int a, int b)
{
    return a + b;
}

int ackermann(int m, int n)
{
    if (m == 0)
        return n + 1;
    if (n == 0)
        return ackermann(m - 1, 1);
    return ackermann(m - 1, ackermann(m, n - 1));
}

int main()
{
    printf("%d\n", six(1, 2, 3, 4, 5, 6));
    printf("%c%c\n", next_char('a', 1), next_char('z', -25));
    printf("%d\n", add(add(1, 2), add(add(3, 4), 5)));
    printf("%d\n", six(add(1, 0), 2, add(1, 2), 4, add(2, 3), 6));
    printf("%d\n", ackermann(2, 3));
    /* Ten arguments: the last four go on the stack. */
    printf("%d %d %d %d %d %d %d %d %d\n", 1, 2, 3, 4, 5, 6, add(3, 4), 8, 9);
    return add(20, 22);
}
