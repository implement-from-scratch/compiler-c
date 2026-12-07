// expect: 5:9: redefinition of 'x'
int main()
{
    int x = 1;
    int x = 2;
    return x;
}
