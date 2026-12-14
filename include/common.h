/*
 * common.h - types and helpers shared by every stage of the compiler.
 */
#ifndef JSONC_COMMON_H
#define JSONC_COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Limits. They keep every recursive pass far away from a C stack overflow. */
#define JSONC_MAX_NESTING  1000   /* nested { [ ( in the source text          */
#define JSONC_MAX_DEPTH    2000   /* depth of one value or expression tree,
                                     also after following @references       */
#define JSONC_MAX_EXPANDED 100000 /* operations in one expression after
                                     following @references                  */

/* A position in the source file. Lines and columns start at 1;
   columns count bytes, so a tab is one column. */
typedef struct {
    int line;
    int col;
} SrcPos;

/* The static types of the language. TY_ERROR marks a value whose type could
   not be computed because an error was already reported. */
typedef enum {
    TY_ERROR,
    TY_NUMBER,
    TY_STRING,
    TY_BOOL,
    TY_NULL,
    TY_OBJECT,
    TY_ARRAY
} Type;

/* Every operator of the expression language. OP_CAT is string
   concatenation: the parser produces OP_ADD for '+', and the type checker
   turns it into OP_CAT when both operands are strings. */
typedef enum {
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_CAT,
    OP_LT, OP_LE, OP_GT, OP_GE, OP_EQ, OP_NE,
    OP_AND, OP_OR,
    OP_NEG, OP_NOT, OP_NUM, OP_STR
} Op;

const char *type_name(Type t);
const char *op_symbol(Op op);   /* as written in source or TAC: "+", "<=" */
const char *op_mnemonic(Op op); /* as written in assembly: "add", "le"  */
bool op_is_commutative(Op op);

/* Allocation that never returns NULL: on failure the program exits. */
void *xmalloc(size_t n);
void *xcalloc(size_t count, size_t size);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);

/* Make room for one more element in a growable array. */
#define VEC_RESERVE(ptr, count, cap)                                    \
    do {                                                                \
        if ((count) >= (cap)) {                                         \
            (cap) = (cap) ? (cap) * 2 : 8;                              \
            (ptr) = xrealloc((ptr), (size_t)(cap) * sizeof *(ptr));     \
        }                                                               \
    } while (0)

/* A growable string. Start with StrBuf sb = {0}. */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

void sb_putc(StrBuf *sb, char c);
void sb_puts(StrBuf *sb, const char *s);
void sb_printf(StrBuf *sb, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
void sb_free(StrBuf *sb);

/* Write s as a JSON string literal, quotes and escapes included. */
void sb_put_json_string(StrBuf *sb, const char *s);
void fput_json_string(FILE *out, const char *s);

/* Shortest text that reads back as exactly v: 8080, 0.1, 1e+21, -0.
   Non-finite values come out as inf, -inf and nan. */
void format_number(char *buf, size_t size, double v);

/* True if s (with optional surrounding spaces) is a JSON number whose value
   is finite; stores the value in *out. */
bool parse_json_number(const char *s, double *out);

#endif
