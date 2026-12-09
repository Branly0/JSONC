/*
 * ========================================================================
 *  THROWAWAY SMOKE-TEST PARSER -- NOT THE REAL JSONC GRAMMAR.
 *  It only exists to prove flex + bison + gcc build together via the
 *  Makefile. The only accepted input is "{}".
 *  Replace this whole file when implementing the real grammar (Module 4).
 * ========================================================================
 */
%{
#include <stdio.h>

int yylex(void);
void yyerror(const char *msg);
%}

%token SMOKE_LBRACE SMOKE_RBRACE SMOKE_UNKNOWN

%%
input : SMOKE_LBRACE SMOKE_RBRACE ;
%%

void yyerror(const char *msg)
{
    fprintf(stderr, "smoke parser: %s\n", msg);
}
