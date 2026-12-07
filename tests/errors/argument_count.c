// expect: 9:12: 'add' takes 2 arguments, not 3
int add(int a, int b)
{
    return a + b;
}

int main()
{
    return add(1, 2, 3);
}
