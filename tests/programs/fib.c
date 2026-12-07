// Recursion and iteration.
int printf(char *fmt, ...);

int fib(int n)
{
    if (n < 2)
        return n;
    return fib(n - 1) + fib(n - 2);
}

int fib_loop(int n)
{
    int a = 0, b = 1;
    for (int i = 0; i < n; i++) {
        int t = a + b;
        a = b;
        b = t;
    }
    return a;
}

int main()
{
    for (int i = 0; i <= 20; i += 5)
        printf("fib(%d) = %d = %d\n", i, fib(i), fib_loop(i));
    return fib(10);
}
