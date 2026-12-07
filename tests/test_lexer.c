/* Unit tests for src/lexer.c. (Invalid input exits, so the integration
 * tests check those cases.) */
#include "arena.h"
#include "check.h"
#include "error.h"
#include "lexer.h"

#include <string.h>

static bool text_is(const token_t *t, const char *s)
{
    return t->len == (int)strlen(s) && strncmp(t->loc, s, (size_t)t->len) == 0;
}

int main(void)
{
    const char *src = "int main() { return 0x1f + 'a' - x2 <= y; } // done\n/* gone */ \"hi\\n\"";
    error_init("test.c", src);
    token_t *t = tokenize(src);

    CHECK(t[0].kind == TK_KEYWORD && text_is(&t[0], "int"));
    CHECK(t[1].kind == TK_IDENT && text_is(&t[1], "main"));
    CHECK(token_is(&t[2], "(") && token_is(&t[3], ")") && token_is(&t[4], "{"));
    CHECK(t[5].kind == TK_KEYWORD && token_is(&t[5], "return"));
    CHECK(t[6].kind == TK_NUM && t[6].value == 31 && text_is(&t[6], "0x1f"));
    CHECK(token_is(&t[7], "+"));
    CHECK(t[8].kind == TK_NUM && t[8].value == 'a' && t[8].len == 3);
    CHECK(token_is(&t[9], "-"));
    CHECK(t[10].kind == TK_IDENT && text_is(&t[10], "x2"));
    CHECK(token_is(&t[11], "<=") && t[11].len == 2); /* longest match, not "<" */
    CHECK(t[12].kind == TK_IDENT && token_is(&t[13], ";") && token_is(&t[14], "}"));
    /* Comments vanish; the string's escape is decoded and a NUL added. */
    CHECK(t[15].kind == TK_STR && t[15].str_len == 4 && memcmp(t[15].str, "hi\n", 4) == 0);
    CHECK(t[15].len == 6); /* "hi\n" in the source, quotes included */
    CHECK(t[16].kind == TK_EOF);

    /* A keyword prefix is still a name; a token points into the source. */
    const char *src2 = "returns intx int";
    error_init("test.c", src2);
    t = tokenize(src2);
    CHECK(t[0].kind == TK_IDENT && t[1].kind == TK_IDENT && t[2].kind == TK_KEYWORD);
    CHECK(t[2].loc == src2 + 13);

    arena_free_all();
    printf("lexer tests passed\n");
    return 0;
}
