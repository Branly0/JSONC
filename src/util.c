/*
 * util.c - memory, strings, JSON text helpers and operator tables.
 */
#include "common.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

const char *type_name(Type t)
{
    switch (t) {
    case TY_NUMBER: return "number";
    case TY_STRING: return "string";
    case TY_BOOL:   return "boolean";
    case TY_NULL:   return "null";
    case TY_OBJECT: return "object";
    case TY_ARRAY:  return "array";
    default:        return "<error>";
    }
}

static const struct {
    const char *symbol;
    const char *mnemonic;
} OPS[] = {
    [OP_ADD] = {"+", "add"},   [OP_SUB] = {"-", "sub"},
    [OP_MUL] = {"*", "mul"},   [OP_DIV] = {"/", "div"},
    [OP_MOD] = {"%", "mod"},   [OP_CAT] = {"++", "cat"},
    [OP_LT]  = {"<", "lt"},    [OP_LE]  = {"<=", "le"},
    [OP_GT]  = {">", "gt"},    [OP_GE]  = {">=", "ge"},
    [OP_EQ]  = {"==", "eq"},   [OP_NE]  = {"!=", "ne"},
    [OP_AND] = {"&&", "and"},  [OP_OR]  = {"||", "or"},
    [OP_NEG] = {"-", "neg"},   [OP_NOT] = {"!", "not"},
    [OP_NUM] = {"num", "num"}, [OP_STR] = {"str", "str"},
};

const char *op_symbol(Op op) { return OPS[op].symbol; }
const char *op_mnemonic(Op op) { return OPS[op].mnemonic; }

bool op_is_commutative(Op op)
{
    /* IEEE addition and multiplication are commutative (not associative). */
    return op == OP_ADD || op == OP_MUL || op == OP_EQ || op == OP_NE;
}

/* ---------------------------------------------------------------- memory */

static void out_of_memory(void)
{
    fputs("jsonc: error: out of memory\n", stderr);
    exit(2);
}

void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) out_of_memory();
    return p;
}

void *xcalloc(size_t count, size_t size)
{
    void *p = calloc(count ? count : 1, size ? size : 1);
    if (!p) out_of_memory();
    return p;
}

void *xrealloc(void *p, size_t n)
{
    p = realloc(p, n ? n : 1);
    if (!p) out_of_memory();
    return p;
}

char *xstrdup(const char *s)
{
    size_t n = strlen(s) + 1;
    return memcpy(xmalloc(n), s, n);
}

/* --------------------------------------------------------------- strings */

static void sb_reserve(StrBuf *sb, size_t extra)
{
    if (sb->len + extra + 1 <= sb->cap) return;
    size_t cap = sb->cap ? sb->cap : 64;
    while (cap < sb->len + extra + 1) cap *= 2;
    sb->data = xrealloc(sb->data, cap);
    sb->cap = cap;
}

void sb_putc(StrBuf *sb, char c)
{
    sb_reserve(sb, 1);
    sb->data[sb->len++] = c;
    sb->data[sb->len] = '\0';
}

void sb_puts(StrBuf *sb, const char *s)
{
    size_t n = strlen(s);
    sb_reserve(sb, n);
    memcpy(sb->data + sb->len, s, n + 1);
    sb->len += n;
}

void sb_printf(StrBuf *sb, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    sb_reserve(sb, (size_t)n);
    va_start(ap, fmt);
    vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    sb->len += (size_t)n;
}

void sb_free(StrBuf *sb)
{
    free(sb->data);
    sb->data = NULL;
    sb->len = sb->cap = 0;
}

void sb_put_json_string(StrBuf *sb, const char *s)
{
    sb_putc(sb, '"');
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
        case '"':  sb_puts(sb, "\\\""); break;
        case '\\': sb_puts(sb, "\\\\"); break;
        case '\b': sb_puts(sb, "\\b"); break;
        case '\f': sb_puts(sb, "\\f"); break;
        case '\n': sb_puts(sb, "\\n"); break;
        case '\r': sb_puts(sb, "\\r"); break;
        case '\t': sb_puts(sb, "\\t"); break;
        default:
            if (*p < 0x20) sb_printf(sb, "\\u%04x", *p);
            else sb_putc(sb, (char)*p); /* UTF-8 bytes pass through */
        }
    }
    sb_putc(sb, '"');
}

void fput_json_string(FILE *out, const char *s)
{
    StrBuf sb = {0};
    sb_put_json_string(&sb, s);
    fputs(sb.data, out);
    sb_free(&sb);
}

/* --------------------------------------------------------------- numbers */

void format_number(char *buf, size_t size, double v)
{
    if (isnan(v)) {
        snprintf(buf, size, "nan");
    } else if (isinf(v)) {
        snprintf(buf, size, v < 0 ? "-inf" : "inf");
    } else if (v == 0) {
        snprintf(buf, size, signbit(v) ? "-0" : "0");
    } else if (fabs(v) < 1e15 && v == floor(v)) {
        snprintf(buf, size, "%.0f", v);
    } else {
        /* The fewest significant digits that still read back exactly. */
        for (int prec = 1; prec <= 17; prec++) {
            snprintf(buf, size, "%.*g", prec, v);
            if (strtod(buf, NULL) == v) break;
        }
        /* printf writes at least two exponent digits ("1e-05"); drop the
           leading zeros so the output reads "1e-5", as JavaScript prints it. */
        char *e = strchr(buf, 'e');
        if (e) {
            char *digits = e + 1;
            if (*digits == '+' || *digits == '-') digits++;
            char *first = digits;
            while (*first == '0' && first[1] != '\0') first++;
            memmove(digits, first, strlen(first) + 1);
        }
    }
}

bool parse_json_number(const char *s, double *out)
{
    const char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    const char *start = p;
    if (*p == '-') p++;
    if (*p == '0') {
        p++;
    } else if (*p >= '1' && *p <= '9') {
        while (*p >= '0' && *p <= '9') p++;
    } else {
        return false;
    }
    if (*p == '.') {
        p++;
        if (!(*p >= '0' && *p <= '9')) return false;
        while (*p >= '0' && *p <= '9') p++;
    }
    if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '+' || *p == '-') p++;
        if (!(*p >= '0' && *p <= '9')) return false;
        while (*p >= '0' && *p <= '9') p++;
    }
    const char *end = p;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '\0') return false;

    char *copy = xmalloc((size_t)(end - start) + 1);
    memcpy(copy, start, (size_t)(end - start));
    copy[end - start] = '\0';
    double v = strtod(copy, NULL);
    free(copy);
    if (!isfinite(v)) return false;
    *out = v;
    return true;
}
