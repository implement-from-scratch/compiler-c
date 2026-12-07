// expect: 4:12: a void function cannot return a value
void f()
{
    return 1;
}

int main()
{
    f();
    return 0;
}
