// The sieve of Eratosthenes on a global array.
int printf(char *fmt, ...);

char composite[1000];

int main()
{
    int count = 0;
    for (int i = 2; i < 1000; i++) {
        if (composite[i])
            continue;
        count++;
        for (int j = i * i; j < 1000; j += i)
            composite[j] = 1;
    }
    printf("%d primes below 1000\n", count);
    int shown = 0;
    for (int i = 990; i > 0 && shown < 5; i--) {
        if (!composite[i] && i >= 2) {
            printf("%d ", i);
            shown++;
        }
    }
    printf("\n");
    return count % 256;
}
