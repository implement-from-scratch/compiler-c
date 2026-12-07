#include "error.h"

#include "arena.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static const char *g_filename = "<input>";
static const char *g_source = "";

void error_init(const char *filename, const char *source)
{
    g_filename = filename;
    g_source = source;
}

void error_at(const char *loc, const char *fmt, ...)
{
    /* Find the line containing loc, and its number, by scanning from the
     * start: errors are rare, so there is no need to track lines as we go. */
    const char *line = g_source;
    int line_no = 1;
    for (const char *p = g_source; p < loc; p++) {
        if (*p == '\n') {
            line = p + 1;
            line_no++;
        }
    }
    const char *end = loc;
    while (*end && *end != '\n') {
        end++;
    }
    int col = (int)(loc - line) + 1;

    fprintf(stderr, "%s:%d:%d: error: ", g_filename, line_no, col);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    /* The line, then a caret under the column. Tabs are copied so that the
     * caret lines up however wide the terminal shows them. */
    fprintf(stderr, "\n    %.*s\n    ", (int)(end - line), line);
    for (int i = 0; i < col - 1; i++) {
        fputc(line[i] == '\t' ? '\t' : ' ', stderr);
    }
    fprintf(stderr, "^\n");
    arena_free_all();
    exit(1);
}
