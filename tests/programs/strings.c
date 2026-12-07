// String literals, char arithmetic, and functions on char arrays.
int printf(char *fmt, ...);
int puts(char *s);

int length(char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

void reverse(char *s)
{
    char *end = s + length(s) - 1;
    while (s < end) {
        char t = *s;
        *s++ = *end;
        *end-- = t;
    }
}

void upper(char *s)
{
    for (; *s; s++)
        if (*s >= 'a' && *s <= 'z')
            *s = *s - 'a' + 'A';
}

char buffer[32] = "compilers";
char *greeting = "hello, world";

int main()
{
    puts(greeting);
    printf("%d %d\n", length(greeting), length(""));
    reverse(buffer);
    printf("%s\n", buffer);
    upper(buffer);
    printf("%s\n", buffer);
    printf("tab:\t| quote:\" backslash:\\ \n");
    char c = 'z';
    c = c + 1;
    printf("%d %c\n", c, "abc"[1]);
    return length("twelve chars");
}
