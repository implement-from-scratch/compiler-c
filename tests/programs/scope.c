// Block scopes, shadowing, and globals.
int printf(char *fmt, ...);

int x = 1;
int counter;

int next()
{
    counter = counter + 1;
    return counter;
}

int main()
{
    printf("%d\n", x);
    int x = 2;
    printf("%d\n", x);
    {
        int x = 3;
        printf("%d\n", x);
        {
            x = 4;
            int x = 5;
            printf("%d\n", x);
        }
        printf("%d\n", x);
    }
    printf("%d\n", x);
    for (int x = 10; x < 12; x++)
        printf("%d\n", x);
    int first = next();
    int second = next();
    printf("%d %d %d\n", first, second, counter);
    return x;
}
