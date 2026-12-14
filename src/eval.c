/*
 * eval.c - the meaning of every operator (see eval.h).
 *
 * Numbers are IEEE-754 doubles, as in JavaScript: 1/0 is infinity and 0/0 is
 * NaN. Such values may appear inside a computation, but the VM refuses to
 * output them, because JSON cannot represent them.
 */
#include "eval.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

bool value_equal(const Value *a, const Value *b)
{
    if (a->type != b->type) return false;
    switch (a->type) {
    case TY_NUMBER: return a->num == b->num;
    case TY_STRING: return strcmp(a->str, b->str) == 0;
    case TY_BOOL:   return a->b == b->b;
    case TY_NULL:   return true;
    default:        return false;
    }
}

static Value number(double v) { return (Value){.type = TY_NUMBER, .num = v}; }
static Value boolean(bool v) { return (Value){.type = TY_BOOL, .b = v}; }
static Value string(char *s) { return (Value){.type = TY_STRING, .str = s}; }

static char *concat(const char *x, const char *y)
{
    size_t nx = strlen(x), ny = strlen(y);
    char *s = xmalloc(nx + ny + 1);
    memcpy(s, x, nx);
    memcpy(s + nx, y, ny + 1);
    return s;
}

EvalStatus eval_op(Op op, const Value *a, const Value *b, Value *out)
{
    /* Unary operators. */
    switch (op) {
    case OP_NEG:
        if (a->type != TY_NUMBER) return EVAL_TYPE_ERROR;
        *out = number(-a->num);
        return EVAL_OK;
    case OP_NOT:
        if (a->type != TY_BOOL) return EVAL_TYPE_ERROR;
        *out = boolean(!a->b);
        return EVAL_OK;
    case OP_NUM: {
        if (a->type != TY_STRING) return EVAL_TYPE_ERROR;
        double v;
        if (!parse_json_number(a->str, &v)) return EVAL_BAD_NUMBER;
        *out = number(v);
        return EVAL_OK;
    }
    case OP_STR: {
        if (a->type == TY_BOOL) {
            *out = string(xstrdup(a->b ? "true" : "false"));
            return EVAL_OK;
        }
        if (a->type != TY_NUMBER) return EVAL_TYPE_ERROR;
        char buf[40];
        format_number(buf, sizeof buf, a->num);
        *out = string(xstrdup(buf));
        return EVAL_OK;
    }
    default:
        break;
    }

    /* Binary operators. */
    switch (op) {
    case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
        if (a->type != TY_NUMBER || b->type != TY_NUMBER) return EVAL_TYPE_ERROR;
        switch (op) {
        case OP_ADD: *out = number(a->num + b->num); break;
        case OP_SUB: *out = number(a->num - b->num); break;
        case OP_MUL: *out = number(a->num * b->num); break;
        case OP_DIV: *out = number(a->num / b->num); break;
        default:     *out = number(fmod(a->num, b->num)); break;
        }
        return EVAL_OK;
    case OP_CAT:
        if (a->type != TY_STRING || b->type != TY_STRING) return EVAL_TYPE_ERROR;
        *out = string(concat(a->str, b->str));
        return EVAL_OK;
    case OP_LT: case OP_LE: case OP_GT: case OP_GE: {
        int cmp;
        if (a->type == TY_NUMBER && b->type == TY_NUMBER) {
            /* Every comparison with NaN is false, as in IEEE-754. */
            if (isnan(a->num) || isnan(b->num)) {
                *out = boolean(false);
                return EVAL_OK;
            }
            cmp = (a->num > b->num) - (a->num < b->num);
        } else if (a->type == TY_STRING && b->type == TY_STRING) {
            cmp = strcmp(a->str, b->str); /* byte order = code point order */
        } else {
            return EVAL_TYPE_ERROR;
        }
        bool r = op == OP_LT ? cmp < 0 : op == OP_LE ? cmp <= 0
               : op == OP_GT ? cmp > 0 : cmp >= 0;
        *out = boolean(r);
        return EVAL_OK;
    }
    case OP_EQ: case OP_NE:
        if (a->type != b->type) return EVAL_TYPE_ERROR;
        *out = boolean(value_equal(a, b) == (op == OP_EQ));
        return EVAL_OK;
    case OP_AND: case OP_OR:
        if (a->type != TY_BOOL || b->type != TY_BOOL) return EVAL_TYPE_ERROR;
        *out = boolean(op == OP_AND ? (a->b && b->b) : (a->b || b->b));
        return EVAL_OK;
    default:
        return EVAL_TYPE_ERROR;
    }
}
