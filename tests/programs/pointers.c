// Addresses, dereferencing, pointer arithmetic, and pointer differences.
int printf(char *fmt, ...);

void swap(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}

int sum(int *p, int n)
{
    int s = 0;
    while (n-- > 0)
        s += *p++;
    return s;
}

int main()
{
    int x = 3, y = 4;
    swap(&x, &y);
    printf("%d %d\n", x, y);

    int a[5];
    for (int i = 0; i < 5; i++)
        a[i] = i * i;
    int *p = a + 1;
    printf("%d %d %d %d\n", *p, p[2], *(a + 4), 3[a]);
    printf("%d %d\n", &a[4] - &a[1], sum(a, 5));

    int **pp = &p;
    **pp = 100;
    printf("%d\n", a[1]);

    char s[4];
    char *c = s;
    *c++ = 'h';
    *c++ = 'i';
    *c = 0;
    printf("%s %d\n", s, c - s);
    return x * 10 + y;
}
