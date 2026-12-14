/*
 * ir.h - the typed intermediate representation, part 1: the value tree.
 *
 * Decision 2 in CONTEXT.md: the IR has two levels.
 *   1. This typed tree: every node has a static type, references are gone
 *      (a reference simply points at the IR of its target, so the tree is
 *      really a DAG), and nothing depends on the source text any more.
 *      Constant folding happens here.
 *   2. Three-address code (tac.h), lowered from this tree, for basic
 *      blocks, the control-flow graph and the remaining optimisations.
 * Source positions are kept only to print warnings.
 */
#ifndef JSONC_IR_H
#define JSONC_IR_H

#include "ast.h"

typedef enum {
    IR_OBJECT,
    IR_ARRAY,
    IR_CONST,  /* number, string, boolean or null, by type */
    IR_PARAM,  /* $name, a string known only at run time    */
    IR_UNARY,  /* OP_NEG, OP_NOT, OP_NUM, OP_STR            */
    IR_BINARY, /* arithmetic, OP_CAT, comparisons, OP_AND/OP_OR */
    IR_COND    /* c ? a : b                                 */
} IrKind;

typedef struct IrNode IrNode;

struct IrNode {
    IrKind kind;
    Type type;
    SrcPos pos;
    union {
        struct { char **keys; IrNode **values; size_t count; } object;
        struct { IrNode **items; size_t count; } array;
        struct { double num; const char *str; bool b; } c;
        const char *param;
        struct { Op op; IrNode *a; } unary;
        struct { Op op; IrNode *a, *b; } binary;
        struct { IrNode *c, *a, *b; } cond;
    } as;
    IrNode *folded; /* memo for constant folding         */
    int su;         /* Sethi-Ullman label, 0 = not yet    */
};

/* All IR memory belongs to the module and is freed with it. */
typedef struct {
    IrNode *root;
    void **allocs;
    size_t nallocs, cap;
    int folds; /* how many nodes constant folding replaced */
} IrModule;

/* Build the IR from a checked AST (sema_check must have succeeded). */
IrModule *ir_lower(AstNode *document);

/* Optimisation 1: constant folding, algebraic simplification and removal of
   branches that can never run. Uses eval_op, exactly as the VM does. */
void ir_fold(IrModule *m);

/* Sethi-Ullman label of an expression: how many registers it needs when
   evaluated in the best order (see tac.c for how the order is chosen). */
int ir_sethi_ullman(IrNode *n);

void ir_print(FILE *out, const IrNode *n, int indent);
void ir_free(IrModule *m);

#endif
