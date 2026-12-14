
%{
#include <stdio.h>
#include <stdlib.h>
#include "ast.h"

int yylex(void);
void yyerror(const char *msg);
%}

/* Track token positions */
%locations

/* Semantic values */
%union {
    char *text;
    AstNode *node;
}

/* JSON punctuation */
%token LBRACE RBRACE
%token LBRACKET RBRACKET
%token COLON COMMA

/* JSON values */
%token <text> STRING
%token <text> NUMBER
%token TRUE FALSE NULL_TOKEN

/* AST node types for grammar rules */
%type <node> object

%start input

%%

/* Temporary grammar until the complete parser is implemented */
input:
    object
    ;

object:
    LBRACE RBRACE
    {
        $$ = ast_new_object(@1.first_line, @1.first_column);

        if ($$ == NULL)
            YYABORT;
    }
    ;

%%

void yyerror(const char *msg)
{
    fprintf(stderr, "parser error: %s\n", msg);
}
