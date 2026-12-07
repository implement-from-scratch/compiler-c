// The eight queens: how many ways to place them so that none attack.
int printf(char *fmt, ...);

int column[8];

int safe(int row, int col)
{
    for (int r = 0; r < row; r++) {
        int c = column[r];
        if (c == col || c - col == r - row || c - col == row - r)
            return 0;
    }
    return 1;
}

int place(int row)
{
    if (row == 8)
        return 1;
    int ways = 0;
    for (int col = 0; col < 8; col++) {
        if (safe(row, col)) {
            column[row] = col;
            ways += place(row + 1);
        }
    }
    return ways;
}

int main()
{
    int n = place(0);
    printf("%d solutions\n", n);
    return n;
}
