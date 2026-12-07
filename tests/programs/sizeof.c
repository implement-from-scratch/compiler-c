// sizeof on types, arrays, pointers, and expressions it does not evaluate.
int printf(char *fmt, ...);

int g[10];

int main()
{
    int a[3][4];
    char s[7];
    int *p;
    int n = 0;
    printf("%d %d %d %d\n", sizeof(int), sizeof(char), sizeof(int *), sizeof(char **));
    printf("%d %d %d %d\n", sizeof(a), sizeof(a[0]), sizeof(s), sizeof(g));
    printf("%d %d %d\n", sizeof p, sizeof *p, sizeof(int[5]));
    printf("%d %d\n", sizeof(n = 5), n);
    return sizeof(a) / sizeof(a[0][0]);
}
