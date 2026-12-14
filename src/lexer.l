
%{
#include "ast.h"
#include "parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int current_line = 1;
static int current_column = 1;

#define YY_USER_ACTION                                      \
    do {                                                    \
        yylloc.first_line = current_line;                   \
        yylloc.first_column = current_column;               \
        for (int i = 0; i < yyleng; i++) {                  \
            if (yytext[i] == '\n') {                        \
                current_line++;                             \
                current_column = 1;                         \
            } else {                                        \
                current_column++;                           \
            }                                               \
        }                                                   \
        yylloc.last_line = current_line;                    \
        yylloc.last_column = current_column - 1;             \
    } while (0);

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static unsigned int read_unicode(const char *s)
{
    unsigned int value = 0;

    for (int i = 0; i < 4; i++) {
        int digit = hex_value(s[i]);

        if (digit < 0)
            return 0xFFFFFFFFu;

        value = (value << 4) | (unsigned int)digit;
    }

    return value;
}

static size_t encode_utf8(unsigned int cp, char *out)
{
    if (cp <= 0x7F) {
        out[0] = (char)cp;
        return 1;
    }

    if (cp <= 0x7FF) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }

    if (cp <= 0xFFFF) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }

    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static char *decode_json_string(const char *src, size_t length)
{
    char *out = malloc(length + 1);
    size_t i = 0;
    size_t j = 0;

    if (out == NULL)
        return NULL;

    while (i < length) {
        unsigned int cp;

        if (src[i] != '\\') {
            out[j++] = src[i++];
            continue;
        }

        i++;

        if (i >= length)
            goto invalid;

        switch (src[i]) {
            case '"':  out[j++] = '"';  i++; continue;
            case '\\': out[j++] = '\\'; i++; continue;
            case '/':  out[j++] = '/';  i++; continue;
            case 'b':  out[j++] = '\b'; i++; continue;
            case 'f':  out[j++] = '\f'; i++; continue;
            case 'n':  out[j++] = '\n'; i++; continue;
            case 'r':  out[j++] = '\r'; i++; continue;
            case 't':  out[j++] = '\t'; i++; continue;

            case 'u':
                if (i + 4 >= length)
                    goto invalid;

                cp = read_unicode(src + i + 1);

                if (cp == 0xFFFFFFFFu)
                    goto invalid;

                i += 5;

                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    unsigned int low;

                    if (i + 5 >= length ||
                        src[i] != '\\' || src[i + 1] != 'u')
                        goto invalid;

                    low = read_unicode(src + i + 2);

                    if (low < 0xDC00 || low > 0xDFFF)
                        goto invalid;

                    cp = 0x10000 +
                         ((cp - 0xD800) << 10) +
                         (low - 0xDC00);

                    i += 6;
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    goto invalid;
                }

                j += encode_utf8(cp, out + j);
                continue;

            default:
                goto invalid;
        }
    }

    out[j] = '\0';
    return out;

invalid:
    free(out);
    return NULL;
}
%}

%option noyywrap nounput noinput

%%

"{"         { return LBRACE; }
"}"         { return RBRACE; }
"["         { return LBRACKET; }
"]"         { return RBRACKET; }
":"         { return COLON; }
","         { return COMMA; }

\"([^\"\\\001-\037]|\\.)*\" {
                yylval.text = decode_json_string(
                    yytext + 1,
                    (size_t)yyleng - 2
                );

                if (yylval.text == NULL) {
                    fprintf(stderr,
                            "Lexer error at line %d, column %d: invalid string escape or memory allocation failure\n",
                            yylloc.first_line,
                            yylloc.first_column);
                    return YYUNDEF;
                }

                return STRING;
            }

    -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][-+]?[0-9]+)? {
    yylval.text = malloc((size_t)yyleng + 1);

    if (yylval.text == NULL) {
        fprintf(stderr, "Lexer error: memory allocation failed\n");
        exit(EXIT_FAILURE);
    }

    memcpy(yylval.text, yytext, (size_t)yyleng);
    yylval.text[yyleng] = '\0';

    return NUMBER;
}

[-+.0-9eE]+ {
    fprintf(stderr,
            "Lexer error at line %d, column %d: invalid number '%s'\n",
            yylloc.first_line,
            yylloc.first_column,
            yytext);
    return YYUNDEF;
}

"true" {
    return TRUE;
}

"false" {
    return FALSE;
}

"null" {
    return NULL_TOKEN;
}

[a-zA-Z][a-zA-Z0-9_]* {
    fprintf(stderr,
            "Lexer error at line %d, column %d: invalid keyword '%s'\n",
            yylloc.first_line,
            yylloc.first_column,
            yytext);
    return YYUNDEF;
}

[ \t\r\n]+  { /* Ignore JSON whitespace */ }

.           {
                fprintf(stderr,
                        "Lexer error at line %d, column %d: unexpected character '%s'\n",
                        yylloc.first_line,
                        yylloc.first_column,
                        yytext);
                return YYUNDEF;
            }

%%
