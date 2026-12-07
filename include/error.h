#ifndef ERROR_H
#define ERROR_H

/* Errors stop the compilation at the first problem, pointing at it:
 *
 *   prog.c:3:12: error: undeclared variable 'y'
 *       return y + 1;
 *              ^
 */

/* Remembers the file being compiled, for messages. */
void error_init(const char *filename, const char *source);

/* Reports an error at loc (a pointer into the source) and exits with 1. */
_Noreturn void error_at(const char *loc, const char *fmt, ...)
    __attribute__((format(printf, 2, 3), noreturn)); /* both spellings, for cppcheck */

#endif /* ERROR_H */
