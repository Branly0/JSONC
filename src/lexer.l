/*
 * lexer.l - the scanner (lexical analysis, course module 3).
 *
 * Flex turns this file into build/lexer.c. Each rule is a regular expression
 * and an action. Flex always takes the LONGEST match, and when two rules match
 * the same length it takes the one written FIRST. Several rules below rely on
 * that, so the order matters.
 *
 * Positions: YY_USER_ACTION runs before every action and records where the
 * token starts and ends in yylloc (lines and columns from 1, columns count
 * bytes). Errors are reported at the start of the first wrong token.
 */
%{
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "diag.h"
#include "lexer.h"
#include "parser.h"

static int cur_line = 1;
static int cur_col = 1;
static int nesting = 0; /* currently open { [ ( */
static bool fatal = false; /* after this error, scanning more would only produce noise */

static void update_location(void)
{
    yylloc.first_line = cur_line;
    yylloc.first_column = cur_col;
    for (int i = 0; i < yyleng; i++) {
        if (yytext[i] == '\n') {
            cur_line++;
            cur_col = 1;
        } else {
            cur_col++;
        }
    }
    yylloc.last_line = cur_line;
    yylloc.last_column = cur_col;
}

#define YY_USER_ACTION update_location();

static SrcPos token_start(void)
{
    return (SrcPos){yylloc.first_line, yylloc.first_column};
}

/* Report a lexical error and tell the parser to stop. Returning YYerror
   makes Bison abort without printing a second "syntax error" message. */
static int lex_error(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static int lex_error(const char *fmt, ...)
{
    char msg[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    diag_error(token_start(), "%s", msg);
    return TOK_YYerror;
}

static int open_bracket(int token)
{
    if (++nesting > JSONC_MAX_NESTING) {
        fatal = true;
        return lex_error("nesting is deeper than %d levels", JSONC_MAX_NESTING);
    }
    return token;
}

static int close_bracket(int token)
{
    if (nesting > 0) nesting--;
    return token;
}

/* ---- strings ---------------------------------------------------------- */

static void put_utf8(char **out, uint32_t cp)
{
    unsigned char *o = (unsigned char *)*out;
    if (cp < 0x80) {
        *o++ = (unsigned char)cp;
    } else if (cp < 0x800) {
        *o++ = (unsigned char)(0xC0 | (cp >> 6));
        *o++ = (unsigned char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        *o++ = (unsigned char)(0xE0 | (cp >> 12));
        *o++ = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        *o++ = (unsigned char)(0x80 | (cp & 0x3F));
    } else {
        *o++ = (unsigned char)(0xF0 | (cp >> 18));
        *o++ = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
        *o++ = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        *o++ = (unsigned char)(0x80 | (cp & 0x3F));
    }
    *out = (char *)o;
}

/* Length of the valid UTF-8 sequence at p, or 0 if it is not valid
   (bad lead byte, missing continuation, overlong form, surrogate, > U+10FFFF). */
static int utf8_length(const unsigned char *p, size_t avail)
{
    if (p[0] < 0x80) return 1;
    int n;
    uint32_t cp;
    if (p[0] >= 0xC2 && p[0] <= 0xDF) { n = 2; cp = p[0] & 0x1F; }
    else if (p[0] >= 0xE0 && p[0] <= 0xEF) { n = 3; cp = p[0] & 0x0F; }
    else if (p[0] >= 0xF0 && p[0] <= 0xF4) { n = 4; cp = p[0] & 0x07; }
    else return 0;
    if ((size_t)n > avail) return 0;
    for (int i = 1; i < n; i++) {
        if ((p[i] & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    if (n == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) return 0;
    if (n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return 0;
    return n;
}

static int hex4(const char *p, uint32_t *out)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}

/* Decode the body of a string literal (without its quotes). Returns a new
   string, or NULL with *why set. The result is never longer than the input:
   every escape is at least as long as the bytes it stands for.
   On failure *at is the byte offset (inside the body) of the bad character
   or escape, so the error can point at it instead of at the opening quote. */
static char *decode_string(const char *s, size_t len, const char **why, size_t *at)
{
    char *result = xmalloc(len + 1);
    char *out = result;
    size_t i = 0;
    size_t start = 0; /* where the character or escape being decoded begins */
    while (i < len) {
        start = i;
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20) {
            *why = "control character inside a string (write it as an escape such as \\n)";
            goto fail;
        }
        if (c != '\\') {
            int n = utf8_length((const unsigned char *)s + i, len - i);
            if (n == 0) {
                *why = "string is not valid UTF-8";
                goto fail;
            }
            memcpy(out, s + i, (size_t)n);
            out += n;
            i += (size_t)n;
            continue;
        }
        char e = s[i + 1]; /* the regex guarantees a character after '\' */
        i += 2;
        switch (e) {
        case '"':  *out++ = '"'; break;
        case '\\': *out++ = '\\'; break;
        case '/':  *out++ = '/'; break;
        case 'b':  *out++ = '\b'; break;
        case 'f':  *out++ = '\f'; break;
        case 'n':  *out++ = '\n'; break;
        case 'r':  *out++ = '\r'; break;
        case 't':  *out++ = '\t'; break;
        case 'u': {
            uint32_t cp, low;
            if (i + 4 > len || !hex4(s + i, &cp)) {
                *why = "\\u must be followed by four hexadecimal digits";
                goto fail;
            }
            i += 4;
            if (cp >= 0xD800 && cp <= 0xDBFF) {
                /* High surrogate: must be followed by \u + low surrogate. */
                if (i + 6 > len || s[i] != '\\' || s[i + 1] != 'u' ||
                    !hex4(s + i + 2, &low) || low < 0xDC00 || low > 0xDFFF) {
                    *why = "invalid \\u escape: a high surrogate must be followed by a low surrogate";
                    goto fail;
                }
                i += 6;
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
            } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                *why = "invalid \\u escape: lone low surrogate";
                goto fail;
            } else if (cp == 0) {
                *why = "\\u0000 is not supported in strings";
                goto fail;
            }
            put_utf8(&out, cp);
            break;
        }
        default:
            *why = "invalid escape sequence in string";
            goto fail;
        }
    }
    *out = '\0';
    return result;
fail:
    *at = start;
    free(result);
    return NULL;
}

static int string_token(void)
{
    const char *why = NULL;
    size_t at = 0;
    char *s = decode_string(yytext + 1, (size_t)yyleng - 2, &why, &at);
    if (!s) {
        /* A string never spans lines, so the bad byte is on the token's line:
           +1 skips the opening quote. */
        SrcPos p = token_start();
        p.col += 1 + (int)at;
        diag_error(p, "%s", why);
        return TOK_YYerror;
    }
    yylval.text = s;
    return TOK_STRING;
}

static int unexpected_char(void)
{
    unsigned char c = (unsigned char)yytext[0];
    if (c == '\'') return lex_error("unexpected character ''' (strings use double quotes)");
    if (c >= 0x20 && c < 0x7F) return lex_error("unexpected character '%c'", c);
    return lex_error("unexpected byte 0x%02X", c);
}
%}

%option noyywrap nounput noinput never-interactive

INT      (0|[1-9][0-9]*)
FRAC     (\.[0-9]+)
EXP      ([eE][-+]?[0-9]+)
IDENT    [A-Za-z_][A-Za-z0-9_]*

%%

%{
    /* Runs at every call of yylex(). After a fatal error, report end of
       file: the parser is in error recovery, and end of file makes it stop
       without another message. */
    if (fatal) {
        yylloc.first_line = yylloc.last_line = cur_line;
        yylloc.first_column = yylloc.last_column = cur_col;
        return TOK_YYEOF;
    }
%}

[ \t\r\n]+                      { /* whitespace: only these four, as in JSON */ }
"//"[^\n]*                      { /* line comment */ }
"/*"([^*]|"*"+[^*/])*"*"+"/"    { /* block comment (may span lines) */ }
"/*"                            { fatal = true; /* the rest of the file is inside the comment */
                                  return lex_error("unterminated comment (missing */)"); }

"{"                             { return open_bracket('{'); }
"["                             { return open_bracket('['); }
"("                             { return open_bracket('('); }
"}"                             { return close_bracket('}'); }
"]"                             { return close_bracket(']'); }
")"                             { return close_bracket(')'); }

"<="                            { return TOK_LE; }
">="                            { return TOK_GE; }
"=="                            { return TOK_EQ; }
"!="                            { return TOK_NE; }
"&&"                            { return TOK_AND; }
"||"                            { return TOK_OR; }
[:,?+\-*/%<>!@.]                { return yytext[0]; }

"true"                          { return TOK_TRUE; }
"false"                         { return TOK_FALSE; }
"null"                          { return TOK_NULL_; }

{INT}{FRAC}?{EXP}?              { yylval.text = xstrdup(yytext); return TOK_NUMBER; }
[0-9][0-9A-Za-z_.]*             { return lex_error("invalid number '%s'", yytext); }

\"(\\.|[^"\\\n])*\"             { return string_token(); }
\"(\\.|[^"\\\n])*               { return lex_error("unterminated string (missing closing quote)"); }

"$"{IDENT}                      { yylval.text = xstrdup(yytext + 1); return TOK_PARAM; }
"$"                             { return lex_error("'$' must be followed by a parameter name"); }
{IDENT}                         { yylval.text = xstrdup(yytext); return TOK_IDENT; }

.                               { return unexpected_char(); }

<<EOF>>                         {
                                    yylloc.first_line = yylloc.last_line = cur_line;
                                    yylloc.first_column = yylloc.last_column = cur_col;
                                    return TOK_YYEOF;
                                }

%%

void lexer_begin(FILE *in)
{
    yyin = in;
    cur_line = 1;
    cur_col = 1;
    nesting = 0;
    fatal = false;
}

void lexer_end(void)
{
    yylex_destroy();
}

static const char *token_name(int tok)
{
    switch (tok) {
    case TOK_STRING: return "STRING";
    case TOK_NUMBER: return "NUMBER";
    case TOK_IDENT:  return "IDENT";
    case TOK_PARAM:  return "PARAM";
    case TOK_TRUE:   return "TRUE";
    case TOK_FALSE:  return "FALSE";
    case TOK_NULL_:  return "NULL";
    case TOK_LE:     return "'<='";
    case TOK_GE:     return "'>='";
    case TOK_EQ:     return "'=='";
    case TOK_NE:     return "'!='";
    case TOK_AND:    return "'&&'";
    case TOK_OR:     return "'||'";
    default:         return NULL;
    }
}

int lexer_dump_tokens(FILE *out)
{
    for (;;) {
        int tok = yylex();
        if (tok == TOK_YYerror) return 1;
        fprintf(out, "%d:%d\t", yylloc.first_line, yylloc.first_column);
        if (tok == TOK_YYEOF) {
            fputs("END OF FILE\n", out);
            return 0;
        }
        const char *name = token_name(tok);
        if (name) fputs(name, out);
        else fprintf(out, "'%c'", tok);
        if (tok == TOK_STRING) {
            fputc(' ', out);
            fput_json_string(out, yylval.text);
        } else if (tok == TOK_NUMBER || tok == TOK_IDENT) {
            fprintf(out, " %s", yylval.text);
        } else if (tok == TOK_PARAM) {
            fprintf(out, " $%s", yylval.text);
        }
        fputc('\n', out);
        if (tok == TOK_STRING || tok == TOK_NUMBER || tok == TOK_IDENT || tok == TOK_PARAM)
            free(yylval.text);
    }
}
