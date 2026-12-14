/*
 * eval.h - what every operator means.
 *
 * The optimiser (constant folding) and the virtual machine both call
 * eval_op(), so a value computed at compile time is, by construction,
 * exactly the value the program would compute at run time. That is how the
 * optimisations stay meaning-preserving.
 */
#ifndef JSONC_EVAL_H
#define JSONC_EVAL_H

#include "common.h"

/* A run-time value. Which field is valid depends on type. */
typedef struct {
    Type type;
    double num;      /* TY_NUMBER */
    bool b;          /* TY_BOOL   */
    const char *str; /* TY_STRING */
} Value;

typedef enum {
    EVAL_OK,
    EVAL_TYPE_ERROR, /* operand types do not fit the operator          */
    EVAL_BAD_NUMBER  /* num() of a string that is not a valid number   */
} EvalStatus;

/* Apply op to a (and b for binary operators; NULL for unary ones).
   If the result is a newly built string (OP_CAT, OP_STR), out->str was
   allocated with malloc and the caller must free it or keep it.
   OP_AND and OP_OR are evaluated on two known booleans; short-circuit
   behaviour is handled by the code generator, not here. */
EvalStatus eval_op(Op op, const Value *a, const Value *b, Value *out);

/* True if two values of the same type are equal (bitwise for numbers is
   NOT used here: this is the language's ==, so 0 == -0 and NaN != NaN). */
bool value_equal(const Value *a, const Value *b);

#endif
