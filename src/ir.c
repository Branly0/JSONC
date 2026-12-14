/*
 * ir.c - lowering the AST to the typed IR, constant folding, Sethi-Ullman
 * labels (see ir.h).
 */
#include "ir.h"
#include "diag.h"
#include "eval.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ memory */

static void *track(IrModule *m, void *p)
{
    VEC_RESERVE(m->allocs, m->nallocs, m->cap);
    m->allocs[m->nallocs++] = p;
    return p;
}

static void *alloc(IrModule *m, size_t size) { return track(m, xcalloc(1, size)); }
static char *mstrdup(IrModule *m, const char *s) { return track(m, xstrdup(s)); }

static IrNode *new_node(IrModule *m, IrKind kind, Type type, SrcPos pos)
{
    IrNode *n = alloc(m, sizeof *n);
    n->kind = kind;
    n->type = type;
    n->pos = pos;
    return n;
}

void ir_free(IrModule *m)
{
    if (!m) return;
    for (size_t i = 0; i < m->nallocs; i++) free(m->allocs[i]);
    free(m->allocs);
    free(m);
}

/* ---------------------------------------------------------- lowering */

static IrNode *lower(IrModule *m, AstNode *n)
{
    if (n->ir) return n->ir; /* already lowered: share it */
    IrNode *r = NULL;
    switch (n->kind) {
    case AST_OBJECT: {
        size_t count = n->as.object.count;
        r = new_node(m, IR_OBJECT, TY_OBJECT, n->pos);
        r->as.object.count = count;
        r->as.object.keys = alloc(m, count * sizeof(char *));
        r->as.object.values = alloc(m, count * sizeof(IrNode *));
        for (size_t i = 0; i < count; i++) {
            r->as.object.keys[i] = mstrdup(m, n->as.object.items[i].key);
            r->as.object.values[i] = lower(m, n->as.object.items[i].value);
        }
        break;
    }
    case AST_ARRAY: {
        size_t count = n->as.array.count;
        r = new_node(m, IR_ARRAY, TY_ARRAY, n->pos);
        r->as.array.count = count;
        r->as.array.items = alloc(m, count * sizeof(IrNode *));
        for (size_t i = 0; i < count; i++) r->as.array.items[i] = lower(m, n->as.array.items[i]);
        break;
    }
    case AST_STRING:
        r = new_node(m, IR_CONST, TY_STRING, n->pos);
        r->as.c.str = mstrdup(m, n->as.string);
        break;
    case AST_NUMBER:
        r = new_node(m, IR_CONST, TY_NUMBER, n->pos);
        r->as.c.num = n->as.number.value;
        break;
    case AST_BOOL:
        r = new_node(m, IR_CONST, TY_BOOL, n->pos);
        r->as.c.b = n->as.boolean;
        break;
    case AST_NULL:
        r = new_node(m, IR_CONST, TY_NULL, n->pos);
        break;
    case AST_PARAM:
        r = new_node(m, IR_PARAM, TY_STRING, n->pos);
        r->as.param = mstrdup(m, n->as.param);
        break;
    case AST_REF:
        r = lower(m, n->as.ref.target); /* the reference disappears */
        break;
    case AST_UNARY:
        r = new_node(m, IR_UNARY, n->type, n->pos);
        r->as.unary.op = n->as.unary.op;
        r->as.unary.a = lower(m, n->as.unary.operand);
        break;
    case AST_BINARY:
        r = new_node(m, IR_BINARY, n->type, n->pos);
        r->as.binary.op = n->as.binary.op;
        r->as.binary.a = lower(m, n->as.binary.left);
        r->as.binary.b = lower(m, n->as.binary.right);
        break;
    case AST_COND:
        r = new_node(m, IR_COND, n->type, n->pos);
        r->as.cond.c = lower(m, n->as.cond.cond);
        r->as.cond.a = lower(m, n->as.cond.then_val);
        r->as.cond.b = lower(m, n->as.cond.else_val);
        break;
    case AST_CALL:
        r = new_node(m, IR_UNARY, n->type, n->pos);
        r->as.unary.op = strcmp(n->as.call.name, "num") == 0 ? OP_NUM : OP_STR;
        r->as.unary.a = lower(m, n->as.call.args[0]);
        break;
    }
    n->ir = r;
    return r;
}

IrModule *ir_lower(AstNode *document)
{
    IrModule *m = xcalloc(1, sizeof *m);
    m->root = lower(m, document);
    return m;
}

/* ---------------------------------------------------- constant folding */

static bool is_const(const IrNode *n, Type t) { return n->kind == IR_CONST && n->type == t; }

static Value value_of(const IrNode *n)
{
    return (Value){.type = n->type, .num = n->as.c.num, .b = n->as.c.b, .str = n->as.c.str};
}

static IrNode *make_const(IrModule *m, const Value *v, SrcPos pos)
{
    IrNode *n = new_node(m, IR_CONST, v->type, pos);
    n->as.c.num = v->num;
    n->as.c.b = v->b;
    if (v->type == TY_STRING) n->as.c.str = mstrdup(m, v->str);
    n->folded = n;
    return n;
}

/* Evaluate op on constant operands; NULL if it cannot be done at compile
   time (the program will then fail at run time, exactly as without -O). */
static IrNode *eval_const(IrModule *m, IrNode *n, Op op, IrNode *a, IrNode *b)
{
    Value va = value_of(a), vb = b ? value_of(b) : (Value){0}, out;
    EvalStatus st = eval_op(op, &va, b ? &vb : NULL, &out);
    if (st == EVAL_BAD_NUMBER) {
        StrBuf sb = {0};
        sb_put_json_string(&sb, va.str);
        diag_warning(n->pos, "num(%s) is not a valid number; the program will fail when it runs",
                     sb.data);
        sb_free(&sb);
    }
    if (st != EVAL_OK) return NULL;
    IrNode *c = make_const(m, &out, n->pos);
    if (out.type == TY_STRING && (op == OP_CAT || op == OP_STR)) free((char *)out.str);
    m->folds++;
    return c;
}

static IrNode *fold(IrModule *m, IrNode *n);

static IrNode *fold_unary(IrModule *m, IrNode *n)
{
    IrNode *a = n->as.unary.a = fold(m, n->as.unary.a);
    Op op = n->as.unary.op;
    if (a->kind == IR_CONST) {
        IrNode *c = eval_const(m, n, op, a, NULL);
        return c ? c : n;
    }
    /* --x is x and !!x is x (exactly, also for -0 and NaN). */
    if ((op == OP_NEG || op == OP_NOT) && a->kind == IR_UNARY && a->as.unary.op == op) {
        m->folds++;
        return a->as.unary.a;
    }
    return n;
}

static IrNode *fold_logic(IrModule *m, IrNode *n)
{
    Op op = n->as.binary.op;
    IrNode *a = n->as.binary.a = fold(m, n->as.binary.a);
    if (is_const(a, TY_BOOL)) {
        /* The right side runs only if needed, so this matches run time:
           false && x is false, true && x is x, true || x is true, false || x is x. */
        m->folds++;
        if (op == OP_AND) return a->as.c.b ? fold(m, n->as.binary.b) : a;
        return a->as.c.b ? a : fold(m, n->as.binary.b);
    }
    IrNode *b = n->as.binary.b = fold(m, n->as.binary.b);
    /* x && true is x, x || false is x. */
    if (is_const(b, TY_BOOL) && b->as.c.b == (op == OP_AND)) {
        m->folds++;
        return a;
    }
    return n;
}

static IrNode *fold_binary(IrModule *m, IrNode *n)
{
    Op op = n->as.binary.op;
    if (op == OP_AND || op == OP_OR) return fold_logic(m, n);
    IrNode *a = n->as.binary.a = fold(m, n->as.binary.a);
    IrNode *b = n->as.binary.b = fold(m, n->as.binary.b);
    if (a->kind == IR_CONST && b->kind == IR_CONST) {
        IrNode *c = eval_const(m, n, op, a, b);
        return c ? c : n;
    }
    /* Algebraic identities that hold exactly for every double, including
       -0, infinities and NaN. (x + 0 is NOT one of them: -0 + 0 is +0.) */
    IrNode *r = NULL;
    if (op == OP_MUL && is_const(a, TY_NUMBER) && a->as.c.num == 1) r = b;
    else if ((op == OP_MUL || op == OP_DIV) && is_const(b, TY_NUMBER) && b->as.c.num == 1) r = a;
    else if (op == OP_SUB && is_const(b, TY_NUMBER) && b->as.c.num == 0 && !signbit(b->as.c.num)) r = a;
    else if (op == OP_CAT && is_const(a, TY_STRING) && a->as.c.str[0] == '\0') r = b;
    else if (op == OP_CAT && is_const(b, TY_STRING) && b->as.c.str[0] == '\0') r = a;
    if (r) {
        m->folds++;
        return r;
    }
    return n;
}

static void warn_if_not_finite(const IrNode *v)
{
    if (is_const(v, TY_NUMBER) && !isfinite(v->as.c.num))
        diag_warning(v->pos, "this value is %s; JSON cannot represent it, so the program "
                     "will fail when it runs", isnan(v->as.c.num) ? "not a number" : "infinite");
}

static IrNode *fold(IrModule *m, IrNode *n)
{
    if (n->folded) return n->folded; /* shared node: fold once */
    IrNode *r = n;
    switch (n->kind) {
    case IR_OBJECT:
        for (size_t i = 0; i < n->as.object.count; i++) {
            n->as.object.values[i] = fold(m, n->as.object.values[i]);
            warn_if_not_finite(n->as.object.values[i]);
        }
        break;
    case IR_ARRAY:
        for (size_t i = 0; i < n->as.array.count; i++) {
            n->as.array.items[i] = fold(m, n->as.array.items[i]);
            warn_if_not_finite(n->as.array.items[i]);
        }
        break;
    case IR_CONST:
    case IR_PARAM:
        break;
    case IR_UNARY:
        r = fold_unary(m, n);
        break;
    case IR_BINARY:
        r = fold_binary(m, n);
        break;
    case IR_COND: {
        IrNode *c = n->as.cond.c = fold(m, n->as.cond.c);
        if (is_const(c, TY_BOOL)) {
            /* The other branch can never run: it is dead code. */
            m->folds++;
            r = fold(m, c->as.c.b ? n->as.cond.a : n->as.cond.b);
        } else {
            n->as.cond.a = fold(m, n->as.cond.a);
            n->as.cond.b = fold(m, n->as.cond.b);
        }
        break;
    }
    }
    n->folded = r;
    if (!r->folded) r->folded = r;
    return r;
}

void ir_fold(IrModule *m)
{
    m->root = fold(m, m->root);
    warn_if_not_finite(m->root);
}

/* -------------------------------------------------- Sethi-Ullman labels */

static int max_int(int a, int b) { return a > b ? a : b; }

int ir_sethi_ullman(IrNode *n)
{
    if (n->su) return n->su;
    int l = 0;
    switch (n->kind) {
    case IR_OBJECT:
    case IR_ARRAY:
        return 0; /* not expressions */
    case IR_CONST:
    case IR_PARAM:
        l = 1; /* a leaf is loaded into one register */
        break;
    case IR_UNARY:
        l = ir_sethi_ullman(n->as.unary.a); /* result reuses the register */
        break;
    case IR_BINARY: {
        int la = ir_sethi_ullman(n->as.binary.a), lb = ir_sethi_ullman(n->as.binary.b);
        if (n->as.binary.op == OP_AND || n->as.binary.op == OP_OR) {
            /* Lowered as t = a; jump if decided; t = b. The result t is
               held while b is evaluated. */
            l = max_int(la, lb + 1);
        } else {
            /* The classic rule: evaluate the needier side first; if both
               need the same, one extra register holds the first result. */
            l = la == lb ? la + 1 : max_int(la, lb);
        }
        break;
    }
    case IR_COND: {
        int lc = ir_sethi_ullman(n->as.cond.c);
        int la = ir_sethi_ullman(n->as.cond.a);
        int lb = ir_sethi_ullman(n->as.cond.b);
        /* The result is held while the second branch is evaluated. */
        l = max_int(lc, max_int(la, lb + 1));
        break;
    }
    }
    n->su = l;
    return l;
}

/* --------------------------------------------------------------- print */

static void indent_to(FILE *out, int indent)
{
    for (int i = 0; i < indent; i++) fputs("  ", out);
}

static void print_const(FILE *out, const IrNode *n)
{
    char buf[40];
    switch (n->type) {
    case TY_NUMBER:
        format_number(buf, sizeof buf, n->as.c.num);
        fputs(buf, out);
        break;
    case TY_STRING: fput_json_string(out, n->as.c.str); break;
    case TY_BOOL:   fputs(n->as.c.b ? "true" : "false", out); break;
    default:        fputs("null", out); break;
    }
}

void ir_print(FILE *out, const IrNode *n, int indent)
{
    indent_to(out, indent);
    switch (n->kind) {
    case IR_OBJECT:
        fputs("object\n", out);
        for (size_t i = 0; i < n->as.object.count; i++) {
            indent_to(out, indent + 1);
            fput_json_string(out, n->as.object.keys[i]);
            fputs(":\n", out);
            ir_print(out, n->as.object.values[i], indent + 2);
        }
        return;
    case IR_ARRAY:
        fputs("array\n", out);
        for (size_t i = 0; i < n->as.array.count; i++) ir_print(out, n->as.array.items[i], indent + 1);
        return;
    case IR_CONST:
        print_const(out, n);
        fprintf(out, " : %s\n", type_name(n->type));
        return;
    case IR_PARAM:
        fprintf(out, "param $%s : string\n", n->as.param);
        return;
    case IR_UNARY:
        fprintf(out, "%s : %s\n", op_symbol(n->as.unary.op), type_name(n->type));
        ir_print(out, n->as.unary.a, indent + 1);
        return;
    case IR_BINARY:
        fprintf(out, "%s : %s\n", op_symbol(n->as.binary.op), type_name(n->type));
        ir_print(out, n->as.binary.a, indent + 1);
        ir_print(out, n->as.binary.b, indent + 1);
        return;
    case IR_COND:
        fprintf(out, "?: : %s\n", type_name(n->type));
        ir_print(out, n->as.cond.c, indent + 1);
        ir_print(out, n->as.cond.a, indent + 1);
        ir_print(out, n->as.cond.b, indent + 1);
        return;
    }
}
