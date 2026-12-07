// Quicksort on a global array.
int printf(char *fmt, ...);

int data[20];

void quicksort(int *a, int lo, int hi)
{
    if (lo >= hi)
        return;
    int pivot = a[(lo + hi) / 2];
    int i = lo, j = hi;
    while (i <= j) {
        while (a[i] < pivot)
            i++;
        while (a[j] > pivot)
            j--;
        if (i <= j) {
            int t = a[i];
            a[i] = a[j];
            a[j] = t;
            i++;
            j--;
        }
    }
    quicksort(a, lo, j);
    quicksort(a, i, hi);
}

int main()
{
    int seed = 12345;
    for (int i = 0; i < 20; i++) {
        seed = (seed * 1103 + 12345) % 10007;
        data[i] = seed % 100;
    }
    quicksort(data, 0, 19);
    for (int i = 0; i < 20; i++)
        printf("%d ", data[i]);
    printf("\n");
    for (int i = 1; i < 20; i++)
        if (data[i - 1] > data[i])
            return 1;
    return 0;
}
