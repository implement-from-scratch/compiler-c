// Precedence, associativity, signed division, comparisons, logic.
int printf(char *fmt, ...);

int main()
{
    printf("%d %d %d\n", 1 + 2 * 3, (1 + 2) * 3, 10 - 4 - 3);
    printf("%d %d %d %d\n", 7 / 2, -7 / 2, 7 % 3, -7 % 3);
    printf("%d %d %d\n", -(-5), - -5, +4);
    printf("%d %d %d %d %d %d\n", 1 < 2, 2 < 1, 2 <= 2, 3 > 2, 3 >= 4, 5 == 5);
    printf("%d %d %d %d\n", 1 != 1, !0, !7, !!7);
    printf("%d %d %d %d\n", 1 && 2, 1 && 0, 0 || 3, 0 || 0);
    printf("%d %d\n", 0x1f, 017);
    printf("%d %d\n", 'A', '\n');
    printf("%d\n", 100000 * 1000 / 1000);
    return 42;
}
