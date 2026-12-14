/*
 * ast.h - the abstract syntax tree built by the parser.
 *
 * One node per value or expression, each with its source position. Values
 * are kept exactly as written (a number stays its text); giving them a
 * meaning is the job of semantic analysis (sema.c).
 */
#ifndef JSONC_AST_H
#define JSONC_AST_H

#include "common.h"

typedef enum {
    AST_OBJECT,  /* { "key": value, ... }       */
    AST_ARRAY,   /* [ value, ... ]              */
    AST_STRING,  /* "text" (escapes decoded)    */
    AST_NUMBER,  /* 12.5e3 (kept as text)       */
    AST_BOOL,    /* true / false                */
    AST_NULL,    /* null                        */
    AST_PARAM,   /* $name: run-time parameter   */
    AST_REF,     /* @a.b[0]: another value      */
    AST_UNARY,   /* -x  !x                      */
    AST_BINARY,  /* x + y, x && y, ...          */
    AST_COND,    /* c ? x : y                   */
    AST_CALL     /* num(x), str(x)              */
} AstKind;

typedef struct AstNode AstNode;
typedef struct Symtab Symtab;
struct IrNode;

typedef struct {
    char *key;      /* decoded key text                        */
    SrcPos key_pos; /* where the key starts                    */
    AstNode *value;
} AstMember;

/* One step of a reference path: a key (name != NULL) or an index. */
typedef struct {
    char *name;
    long index;
    SrcPos pos;
} AstPathSeg;

enum { CHECK_NOT_STARTED, CHECK_IN_PROGRESS, CHECK_DONE };

struct AstNode {
    AstKind kind;
    SrcPos pos;  /* operators: the operator; others: the first character */
    int depth;   /* height of this subtree, limited by JSONC_MAX_DEPTH   */

    union {
        struct { AstMember *items; size_t count, cap; Symtab *scope; } object;
        struct { AstNode **items; size_t count, cap; } array;
        char *string;
        struct { char *text; double value; } number;
        bool boolean;
        char *param;
        struct { AstPathSeg *segs; size_t count, cap; AstNode *target; } ref;
        struct { Op op; AstNode *operand; } unary;
        struct { Op op; AstNode *left, *right; } binary;
        struct { AstNode *cond, *then_val, *else_val; } cond;
        struct { char *name; AstNode **args; size_t argc, cap; } call;
    } as;

    /* Filled in by semantic analysis. */
    Type type;
    int check_state;  /* CHECK_*: also detects circular references */
    long exp_size;    /* operations after following references     */
    int exp_depth;    /* depth after following references          */

    /* Filled in by IR lowering (memo, so shared values are lowered once). */
    struct IrNode *ir;
};

/* Constructors. Every char * argument is taken over by the tree. */
AstNode *ast_new_object(SrcPos pos);
void ast_object_add(AstNode *obj, char *key, SrcPos key_pos, AstNode *value);
AstNode *ast_new_array(SrcPos pos);
void ast_array_add(AstNode *arr, AstNode *value);
AstNode *ast_new_string(SrcPos pos, char *text);
AstNode *ast_new_number(SrcPos pos, char *text);
AstNode *ast_new_bool(SrcPos pos, bool value);
AstNode *ast_new_null(SrcPos pos);
AstNode *ast_new_param(SrcPos pos, char *name);
AstNode *ast_new_ref(SrcPos pos);
void ast_ref_add_key(AstNode *ref, char *name, SrcPos pos);
void ast_ref_add_index(AstNode *ref, long index, SrcPos pos);
AstNode *ast_new_unary(SrcPos pos, Op op, AstNode *operand);
AstNode *ast_new_binary(SrcPos pos, Op op, AstNode *left, AstNode *right);
AstNode *ast_new_cond(SrcPos pos, AstNode *c, AstNode *then_val, AstNode *else_val);
AstNode *ast_new_call(SrcPos pos, char *name);
void ast_call_add_arg(AstNode *call, AstNode *arg);

/* Free a whole tree, including symbol tables attached by sema. */
void ast_free(AstNode *n);

/* Print the tree, one node per line, with positions (--ast). */
void ast_print(FILE *out, const AstNode *n, int indent);

/* The reference written back as text, e.g. @server.ports[0]. Caller frees. */
char *ast_ref_text(const AstNode *ref);

/* "an object", "a string", ... for error messages. */
const char *ast_describe(const AstNode *n);

#endif
