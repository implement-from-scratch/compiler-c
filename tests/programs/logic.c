// Short-circuit evaluation and the conditional operator.
int printf(char *fmt, ...);

int calls;

int yes()
{
    calls = calls + 1;
    return 1;
}

int no()
{
    calls = calls + 10;
    return 0;
}

int max(int a, int b)
{
    return a > b ? a : b;
}

int main()
{
    int r = no() && yes();
    printf("%d %d\n", r, calls);
    r = yes() || no();
    printf("%d %d\n", r, calls);
    r = no() || yes() && no();
    printf("%d %d\n", r, calls);
    printf("%d %d %d\n", max(3, 9), max(-1, -5), 1 ? 2 : 3 ? 4 : 5);
    int n = 15;
    printf("%s\n", n % 15 == 0 ? "fizzbuzz" : n % 3 == 0 ? "fizz" : "other");
    return calls;
}
