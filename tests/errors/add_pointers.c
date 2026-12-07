// expect: 6:16: cannot add two pointers
int main()
{
    int a[2];
    int *p = a;
    return *(p + p);
}
