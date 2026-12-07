// Loops, break and continue, the comma operator, and every assignment form.
int printf(char *fmt, ...);

int main()
{
    int total = 0;
    for (int i = 0; i < 10; i++) {
        if (i == 3)
            continue;
        if (i == 8)
            break;
        for (int j = 0; j < 10; j++) {
            if (j > i)
                break;
            total += j;
        }
    }
    printf("%d\n", total);

    int i = 0, j = 10;
    while (i < j)
        i++, j--;
    printf("%d %d\n", i, j);

    int x = 5;
    x += 3;
    x -= 1;
    x *= 4;
    x /= 3;
    x %= 5;
    printf("%d\n", x);

    int a = 5;
    int b = a++;
    int c = ++a;
    printf("%d %d %d\n", a, b, c);
    int d = 10;
    int e = d--;
    int f = --d;
    printf("%d %d %d\n", d, e, f);

    int n = 0;
    while (1) {
        n++;
        if (n * n > 200)
            break;
    }
    printf("%d\n", n);
    for (;;)
        return n;
}
