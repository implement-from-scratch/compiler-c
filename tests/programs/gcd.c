// Euclid, Collatz, and digit sums: loops and arithmetic.
int printf(char *fmt, ...);

int gcd(int a, int b)
{
    while (b != 0) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

int collatz_steps(int n)
{
    int steps = 0;
    while (n != 1) {
        n = n % 2 ? 3 * n + 1 : n / 2;
        steps++;
    }
    return steps;
}

int digit_sum(int n)
{
    int s = 0;
    for (; n > 0; n /= 10)
        s += n % 10;
    return s;
}

int main()
{
    printf("%d %d %d\n", gcd(48, 18), gcd(17, 5), gcd(1071, 462));
    printf("%d %d\n", collatz_steps(27), collatz_steps(97));
    printf("%d\n", digit_sum(987654321));
    return gcd(84, 36);
}
