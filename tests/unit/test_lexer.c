
#include <stdio.h>
#include <stdlib.h>

#include "ast.h"
#include "parser.h"

extern int yylex(void);
extern int yylex_destroy(void);
extern FILE *yyin;

static const char *token_name(int token)
{
    switch (token) {
        case LBRACE:     return "LBRACE";
        case RBRACE:     return "RBRACE";
        case LBRACKET:   return "LBRACKET";
        case RBRACKET:   return "RBRACKET";
        case COLON:      return "COLON";
        case COMMA:      return "COMMA";
        case STRING:     return "STRING";
        case NUMBER:     return "NUMBER";
        case TRUE:       return "TRUE";
        case FALSE:      return "FALSE";
        case NULL_TOKEN: return "NULL_TOKEN";
        default:         return "UNKNOWN";
    }
}

int main(void)
{
    int token;

    yyin = stdin;

    while ((token = yylex()) != 0) {
        printf("%s", token_name(token));

        if (token == STRING || token == NUMBER) {
            printf(": %s", yylval.text);
            free(yylval.text);
        }

        putchar('\n');

        if (token == YYUNDEF) {
            yylex_destroy();
            return EXIT_FAILURE;
        }
    }

    yylex_destroy();
    return EXIT_SUCCESS;
}
