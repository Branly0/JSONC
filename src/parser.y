/*
 * parser.y - the grammar (syntax analysis, course module 4).
 *
 * Bison turns this file into an LALR(1) parser in build/parser.c. Each rule
 * says how a construct is built from smaller ones; the code in { } runs when
 * the rule is recognised ("reduced") and builds the AST bottom-up.
 *
 * The language is JSON, plus expressions wherever a plain value may appear:
 *     arithmetic   + - * / %   (and + on two strings joins them)
 *     comparison   < <= > >= == !=
 *     logic        && || !     (&& and || only evaluate what they need)
 *     choice       cond ? a : b
 *     references   @server.port  @ports[0]  @"key with spaces"
 *     parameters   $name        (a string given when the program runs)
 *     functions    num(x)  str(x)
 * Comments (// and block comments) are removed by the scanner.
 */

%code requires {
#include "ast.h"
}

%code provides {
int yylex(void);
void yyerror(const char *msg);

/* Parse the input attached to the scanner (see lexer.h). Returns the
   document's AST, or NULL after reporting an error. */
AstNode *parse_document(void);
}

%code {
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "common.h"
#include "diag.h"

static AstNode *parsed_document;

static SrcPos at(YYLTYPE loc)
{
    return (SrcPos){loc.first_line, loc.first_column};
}

/* Refuse trees deeper than JSONC_MAX_DEPTH, so that the recursive passes
   after the parser can never overflow the C stack. */
static bool too_deep(AstNode *n)
{
    if (n->depth <= JSONC_MAX_DEPTH) return false;
    diag_error(n->pos, "value or expression is nested more than %d levels deep",
               JSONC_MAX_DEPTH);
    ast_free(n);
    return true;
}

/* Bison does not free the symbols of the rule whose action calls YYABORT or
   YYERROR, so every action that may stop frees what it owns first. YYERROR
   starts error recovery (see members); YYABORT stops parsing for good, which
   is what a too-deep tree needs. */
#define CHECK_DEPTH(n) do { if (too_deep(n)) YYABORT; } while (0)

/* An index in a reference path must be a whole number: @list[2]. */
static bool add_index(AstNode *ref, char *text, SrcPos pos)
{
    char *end;
    long index = strtol(text, &end, 10);
    bool ok = *end == '\0' && index >= 0 && index < 1000000000L;
    if (ok) ast_ref_add_index(ref, index, pos);
    else diag_error(pos, "array index '%s' must be a whole number", text);
    free(text);
    return ok;
}

/* A bare word that is not a function call, e.g. tru or NaN. */
static void unknown_word(char *word, SrcPos pos)
{
    const char *hint = NULL;
    if (strcasecmp(word, "true") == 0 || strncmp(word, "tru", 3) == 0) hint = "true";
    else if (strcasecmp(word, "false") == 0 || strncmp(word, "fals", 4) == 0) hint = "false";
    else if (strcasecmp(word, "null") == 0 || strncmp(word, "nul", 3) == 0 ||
             strcasecmp(word, "none") == 0 || strcasecmp(word, "nil") == 0 ||
             strcmp(word, "undefined") == 0) hint = "null"; /* Python, Lua/Ruby, JavaScript */
    if (hint) diag_error(pos, "unknown word '%s' (did you mean '%s'?)", word, hint);
    else diag_error(pos, "unknown word '%s' (strings need double quotes)", word);
    free(word);
}
}

%locations
%define parse.error detailed
%define api.token.prefix {TOK_}

%union {
    char *text;
    AstNode *node;
}

%token <text> STRING "string" NUMBER "number" IDENT "identifier" PARAM "parameter"
%token TRUE "true" FALSE "false" NULL_ "null"
%token LE "<=" GE ">=" EQ "==" NE "!=" AND "&&" OR "||"

%type <node> value object members array elements expr ref path call args

/* If parsing stops early, Bison frees what is still on its stack. */
%destructor { free($$); } <text>
%destructor { ast_free($$); } <node>

/* Operator precedence, lowest first. Same line = same level;
   %left means a - b - c is (a - b) - c. */
%right '?' ':'
%left OR
%left AND
%left EQ NE
%left '<' LE '>' GE
%left '+' '-'
%left '*' '/' '%'
%precedence '!' UMINUS

%%

document
    : value                         { parsed_document = $1; }
    ;

value
    : object
    | array
    | expr
    ;

object
    : '{' '}'                       { $$ = ast_new_object(at(@1)); }
    | '{' members '}'               { $$ = $2; $$->pos = at(@1); }
    ;

/* Left recursion: Bison parses any number of members in constant stack. */
members
    : STRING ':' value              { $$ = ast_new_object(at(@1));
                                      ast_object_add($$, $1, at(@1), $3);
                                      CHECK_DEPTH($$); }
    | members ',' STRING ':' value  { $$ = $1;
                                      ast_object_add($$, $3, at(@3), $5);
                                      CHECK_DEPTH($$); }
    /* Error recovery ("panic mode"): after a syntax error inside an object,
       Bison pops its stack back to a state where 'error' fits, then skips
       tokens until one can follow it: ',' (the next member) or '}'. So one
       broken member does not hide the errors in the rest of the file. The
       driver still rejects the document: this only finds more errors. */
    | error                         { $$ = ast_new_object(at(@1)); }
    | members ',' error             { $$ = $1; }
    ;

array
    : '[' ']'                       { $$ = ast_new_array(at(@1)); }
    | '[' elements ']'              { $$ = $2; $$->pos = at(@1); }
    ;

elements
    : value                         { $$ = ast_new_array(at(@1));
                                      ast_array_add($$, $1);
                                      CHECK_DEPTH($$); }
    | elements ',' value            { $$ = $1;
                                      ast_array_add($$, $3);
                                      CHECK_DEPTH($$); }
    | error                         { $$ = ast_new_array(at(@1)); }   /* recovery, as above */
    | elements ',' error            { $$ = $1; }
    ;

expr
    : STRING                        { $$ = ast_new_string(at(@1), $1); }
    | NUMBER                        { $$ = ast_new_number(at(@1), $1); }
    | TRUE                          { $$ = ast_new_bool(at(@1), true); }
    | FALSE                         { $$ = ast_new_bool(at(@1), false); }
    | NULL_                         { $$ = ast_new_null(at(@1)); }
    | PARAM                         { $$ = ast_new_param(at(@1), $1); }
    | IDENT                         { unknown_word($1, at(@1)); $$ = NULL; YYERROR; }
    | ref
    | call
    | '(' expr ')'                  { $$ = $2; }
    | '-' expr %prec UMINUS         {
          if ($2->kind == AST_NUMBER && $2->as.number.text[0] != '-') {
              /* -12 is one number literal, as in JSON (but - -12 is not). */
              size_t n = strlen($2->as.number.text);
              char *text = xmalloc(n + 2);
              text[0] = '-';
              memcpy(text + 1, $2->as.number.text, n + 1);
              free($2->as.number.text);
              $2->as.number.text = text;
              $2->pos = at(@1);
              $$ = $2;
          } else {
              $$ = ast_new_unary(at(@1), OP_NEG, $2);
              CHECK_DEPTH($$);
          }
      }
    | '!' expr                      { $$ = ast_new_unary(at(@1), OP_NOT, $2); CHECK_DEPTH($$); }
    | expr '+' expr                 { $$ = ast_new_binary(at(@2), OP_ADD, $1, $3); CHECK_DEPTH($$); }
    | expr '-' expr                 { $$ = ast_new_binary(at(@2), OP_SUB, $1, $3); CHECK_DEPTH($$); }
    | expr '*' expr                 { $$ = ast_new_binary(at(@2), OP_MUL, $1, $3); CHECK_DEPTH($$); }
    | expr '/' expr                 { $$ = ast_new_binary(at(@2), OP_DIV, $1, $3); CHECK_DEPTH($$); }
    | expr '%' expr                 { $$ = ast_new_binary(at(@2), OP_MOD, $1, $3); CHECK_DEPTH($$); }
    | expr '<' expr                 { $$ = ast_new_binary(at(@2), OP_LT, $1, $3); CHECK_DEPTH($$); }
    | expr LE expr                  { $$ = ast_new_binary(at(@2), OP_LE, $1, $3); CHECK_DEPTH($$); }
    | expr '>' expr                 { $$ = ast_new_binary(at(@2), OP_GT, $1, $3); CHECK_DEPTH($$); }
    | expr GE expr                  { $$ = ast_new_binary(at(@2), OP_GE, $1, $3); CHECK_DEPTH($$); }
    | expr EQ expr                  { $$ = ast_new_binary(at(@2), OP_EQ, $1, $3); CHECK_DEPTH($$); }
    | expr NE expr                  { $$ = ast_new_binary(at(@2), OP_NE, $1, $3); CHECK_DEPTH($$); }
    | expr AND expr                 { $$ = ast_new_binary(at(@2), OP_AND, $1, $3); CHECK_DEPTH($$); }
    | expr OR expr                  { $$ = ast_new_binary(at(@2), OP_OR, $1, $3); CHECK_DEPTH($$); }
    | expr '?' expr ':' expr        { $$ = ast_new_cond(at(@2), $1, $3, $5); CHECK_DEPTH($$); }
    ;

ref
    : '@' path                      { $$ = $2; $$->pos = at(@1); }
    ;

path
    : IDENT                         { $$ = ast_new_ref(at(@1)); ast_ref_add_key($$, $1, at(@1)); }
    | STRING                        { $$ = ast_new_ref(at(@1)); ast_ref_add_key($$, $1, at(@1)); }
    | '[' NUMBER ']'                { $$ = ast_new_ref(at(@1));
                                      if (!add_index($$, $2, at(@2))) { ast_free($$); YYERROR; } }
    | path '.' IDENT                { $$ = $1; ast_ref_add_key($$, $3, at(@3)); }
    | path '.' STRING               { $$ = $1; ast_ref_add_key($$, $3, at(@3)); }
    | path '[' NUMBER ']'           { $$ = $1;
                                      if (!add_index($$, $3, at(@3))) { ast_free($$); YYERROR; } }
    ;

call
    : IDENT '(' ')'                 { $$ = ast_new_call(at(@1), $1); }
    | IDENT '(' args ')'            { $$ = $3; $$->as.call.name = $1; $$->pos = at(@1); }
    ;

args
    : expr                          { $$ = ast_new_call(at(@1), NULL);
                                      ast_call_add_arg($$, $1); CHECK_DEPTH($$); }
    | args ',' expr                 { $$ = $1; ast_call_add_arg($$, $3); CHECK_DEPTH($$); }
    ;

%%

void yyerror(const char *msg)
{
    /* Bison's detailed messages start with "syntax error, "; the position
       already says it is an error. yylloc is the unexpected token. */
    const char *prefix = "syntax error, ";
    if (strncmp(msg, prefix, strlen(prefix)) == 0) msg += strlen(prefix);
    diag_error(at(yylloc), "%s", msg);
}

AstNode *parse_document(void)
{
    parsed_document = NULL;
    int rc = yyparse();
    if (rc != 0 || diag_errors > 0) {
        ast_free(parsed_document);
        return NULL;
    }
    return parsed_document;
}
