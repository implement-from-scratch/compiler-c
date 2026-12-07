// Two-dimensional arrays: matrix multiplication.
int printf(char *fmt, ...);

int a[3][3];
int b[3][3];
int c[3][3];

int main()
{
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            a[i][j] = i + j;
            b[i][j] = i == j ? 2 : 0;
        }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            int s = 0;
            for (int k = 0; k < 3; k++)
                s += a[i][k] * b[k][j];
            c[i][j] = s;
        }
    int trace = 0;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            printf("%d ", c[i][j]);
        printf("\n");
        trace += c[i][i];
    }
    int local[2][3];
    local[1][2] = 7;
    int *flat = &local[0][0];
    printf("%d\n", flat[5]);
    return trace;
}
