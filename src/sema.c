/*
 * sema.c - semantic analysis (see sema.h).
 *
 * Two passes over the AST:
 *   1. scopes:  build one symbol table per object, reporting duplicate keys;
 *   2. types:   compute the type of every value bottom-up, resolving
 *               @references through the symbol tables on the way.
 * Pass 2 is a depth-first search: a node is CHECK_IN_PROGRESS while its
 * operands are being checked, so meeting such a node again through a
 * reference means the reference leads back to itself (a cycle).
 */
#include "sema.h"
#include "diag.h"
#include "symtab.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static AstNode *root;
static bool depth_reported;

/* ------------------------------------------------- pass 1: scopes/keys */

static char *quoted(const char *s)
{
    StrBuf sb = {0};
    sb_put_json_string(&sb, s);
    return sb.data;
}

static void build_scopes(AstNode *n)
{
    if (n->kind == AST_ARRAY) {
        for (size_t i = 0; i < n->as.array.count; i++) build_scopes(n->as.array.items[i]);
        return;
    }
    if (n->kind != AST_OBJECT) return;

    n->as.object.scope = symtab_new();
    for (size_t i = 0; i < n->as.object.count; i++) {
        AstMember *m = &n->as.object.items[i];
        if (!symtab_insert(n->as.object.scope, m->key, (long)i)) {
            long first = symtab_lookup(n->as.object.scope, m->key);
            char *q = quoted(m->key);
            diag_error(m->key_pos, "duplicate key %s in the same object", q);
            diag_note(n->as.object.items[first].key_pos, "%s was first defined here", q);
            free(q);
        }
        build_scopes(m->value);
    }
}

/* -------------------------------------------------- references (paths) */

/* Follow the path of an @reference from the document root. */
static AstNode *resolve(AstNode *ref)
{
    AstNode *cur = root;
    for (size_t i = 0; i < ref->as.ref.count; i++) {
        const AstPathSeg *seg = &ref->as.ref.segs[i];
        char *text = ast_ref_text(ref);
        if (seg->name) {
            if (cur->kind != AST_OBJECT) {
                char *q = quoted(seg->name);
                diag_error(seg->pos, "%s: cannot look up key %s in %s", text, q, ast_describe(cur));
                free(q);
                free(text);
                return NULL;
            }
            long idx = symtab_lookup(cur->as.object.scope, seg->name);
            if (idx < 0) {
                char *q = quoted(seg->name);
                diag_error(seg->pos, "%s: there is no key %s here", text, q);
                free(q);
                free(text);
                return NULL;
            }
            cur = cur->as.object.items[idx].value;
        } else {
            if (cur->kind != AST_ARRAY) {
                diag_error(seg->pos, "%s: cannot index %s with [%ld]", text, ast_describe(cur), seg->index);
                free(text);
                return NULL;
            }
            if ((size_t)seg->index >= cur->as.array.count) {
                diag_error(seg->pos, "%s: index %ld is out of range (the array has %zu element%s)",
                           text, seg->index, cur->as.array.count,
                           cur->as.array.count == 1 ? "" : "s");
                free(text);
                return NULL;
            }
            cur = cur->as.array.items[seg->index];
        }
        free(text);
    }
    return cur;
}

/* ------------------------------------------------------ pass 2: types */

static Type check(AstNode *n, int depth);

static bool is_container(const AstNode *n)
{
    return n->kind == AST_OBJECT || n->kind == AST_ARRAY;
}

static long add_sizes(long a, long b)
{
    long s = a + b;
    return s > JSONC_MAX_EXPANDED ? JSONC_MAX_EXPANDED + 1 : s;
}

static int max_int(int a, int b) { return a > b ? a : b; }

/* Limits that keep the later recursive passes safe, checked on every value
   that is an expression (not on objects or arrays). Reported once: when one
   value is too large, every value that refers to it is too, and a page of
   identical errors would hide the one that matters. */
static bool limit_reported;

static void check_limits(AstNode *v)
{
    if (is_container(v) || v->type == TY_ERROR || limit_reported) return;
    if (v->exp_size > JSONC_MAX_EXPANDED || v->exp_depth > JSONC_MAX_DEPTH) limit_reported = true;
    if (v->exp_size > JSONC_MAX_EXPANDED)
        diag_error(v->pos, "expression is too large after following references "
                   "(more than %d operations)", JSONC_MAX_EXPANDED);
    else if (v->exp_depth > JSONC_MAX_DEPTH)
        diag_error(v->pos, "expression is nested more than %d levels deep "
                   "after following references", JSONC_MAX_DEPTH);
}

static Type check_ref(AstNode *n, int depth)
{
    AstNode *target = resolve(n);
    if (!target) return TY_ERROR;
    if (is_container(target)) {
        char *text = ast_ref_text(n);
        diag_error(n->pos, "%s refers to %s; a reference must point to a string, "
                   "number, boolean or null", text, ast_describe(target));
        free(text);
        return TY_ERROR;
    }
    if (target->check_state == CHECK_IN_PROGRESS) {
        char *text = ast_ref_text(n);
        diag_error(n->pos, "circular reference: %s depends on its own value", text);
        free(text);
        return TY_ERROR;
    }
    n->as.ref.target = target;
    Type t = check(target, depth + 1);
    n->exp_size = target->exp_size; /* a reference stands for its target */
    n->exp_depth = target->exp_depth;
    return t;
}

static Type check_unary(AstNode *n, int depth)
{
    AstNode *a = n->as.unary.operand;
    Type ta = check(a, depth + 1);
    n->exp_size = add_sizes(1, a->exp_size);
    n->exp_depth = 1 + a->exp_depth;
    if (ta == TY_ERROR) return TY_ERROR;
    if (n->as.unary.op == OP_NEG) {
        if (ta == TY_NUMBER) return TY_NUMBER;
        diag_error(n->pos, "operator '-' needs a number, but this is a %s", type_name(ta));
    } else {
        if (ta == TY_BOOL) return TY_BOOL;
        diag_error(n->pos, "operator '!' needs a boolean, but this is a %s", type_name(ta));
    }
    return TY_ERROR;
}

static Type check_binary(AstNode *n, int depth)
{
    AstNode *l = n->as.binary.left, *r = n->as.binary.right;
    Type tl = check(l, depth + 1);
    Type tr = check(r, depth + 1);
    n->exp_size = add_sizes(1, add_sizes(l->exp_size, r->exp_size));
    n->exp_depth = 1 + max_int(l->exp_depth, r->exp_depth);
    if (tl == TY_ERROR || tr == TY_ERROR) return TY_ERROR;

    Op op = n->as.binary.op;
    const char *sym = op_symbol(op);
    switch (op) {
    case OP_ADD:
        if (tl == TY_NUMBER && tr == TY_NUMBER) return TY_NUMBER;
        if (tl == TY_STRING && tr == TY_STRING) {
            n->as.binary.op = OP_CAT; /* '+' on strings joins them */
            return TY_STRING;
        }
        if ((tl == TY_STRING && tr == TY_NUMBER) || (tl == TY_NUMBER && tr == TY_STRING))
            diag_error(n->pos, "operator '+' cannot join a %s and a %s "
                       "(use str() to join them as text, or num() to add them as numbers)",
                       type_name(tl), type_name(tr));
        else
            diag_error(n->pos, "operator '+' needs two numbers or two strings, "
                       "but got a %s and a %s", type_name(tl), type_name(tr));
        return TY_ERROR;
    case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
        if (tl == TY_NUMBER && tr == TY_NUMBER) return TY_NUMBER;
        diag_error(n->pos, "operator '%s' needs two numbers, but got a %s and a %s",
                   sym, type_name(tl), type_name(tr));
        return TY_ERROR;
    case OP_LT: case OP_LE: case OP_GT: case OP_GE:
        if (tl == tr && (tl == TY_NUMBER || tl == TY_STRING)) return TY_BOOL;
        diag_error(n->pos, "operator '%s' compares two numbers or two strings, "
                   "but got a %s and a %s", sym, type_name(tl), type_name(tr));
        return TY_ERROR;
    case OP_EQ: case OP_NE:
        if (tl == tr) return TY_BOOL;
        diag_error(n->pos, "operator '%s' cannot compare a %s with a %s",
                   sym, type_name(tl), type_name(tr));
        return TY_ERROR;
    case OP_AND: case OP_OR:
        if (tl == TY_BOOL && tr == TY_BOOL) return TY_BOOL;
        diag_error(n->pos, "operator '%s' needs two booleans, but got a %s and a %s",
                   sym, type_name(tl), type_name(tr));
        return TY_ERROR;
    default:
        return TY_ERROR;
    }
}

static Type check_cond(AstNode *n, int depth)
{
    AstNode *c = n->as.cond.cond, *a = n->as.cond.then_val, *b = n->as.cond.else_val;
    Type tc = check(c, depth + 1);
    Type ta = check(a, depth + 1);
    Type tb = check(b, depth + 1);
    n->exp_size = add_sizes(1, add_sizes(c->exp_size, add_sizes(a->exp_size, b->exp_size)));
    n->exp_depth = 1 + max_int(c->exp_depth, max_int(a->exp_depth, b->exp_depth));
    if (tc == TY_ERROR || ta == TY_ERROR || tb == TY_ERROR) return TY_ERROR;
    if (tc != TY_BOOL) {
        diag_error(n->pos, "the condition before '?' must be a boolean, but it is a %s", type_name(tc));
        return TY_ERROR;
    }
    if (ta != tb) {
        diag_error(n->pos, "both choices of '?:' must have the same type, "
                   "but they are a %s and a %s", type_name(ta), type_name(tb));
        return TY_ERROR;
    }
    return ta;
}

static Type check_call(AstNode *n, int depth)
{
    const char *name = n->as.call.name;
    Type targ = TY_ERROR;
    long size = 1;
    int d = 1;
    for (size_t i = 0; i < n->as.call.argc; i++) {
        AstNode *a = n->as.call.args[i];
        Type t = check(a, depth + 1);
        if (i == 0) targ = t;
        size = add_sizes(size, a->exp_size);
        d = max_int(d, 1 + a->exp_depth);
    }
    n->exp_size = size;
    n->exp_depth = d;

    bool is_num = strcmp(name, "num") == 0, is_str = strcmp(name, "str") == 0;
    if (!is_num && !is_str) {
        diag_error(n->pos, "unknown function '%s' (the functions are num and str)", name);
        return TY_ERROR;
    }
    if (n->as.call.argc != 1) {
        diag_error(n->pos, "%s() takes exactly 1 argument, but got %zu", name, n->as.call.argc);
        return TY_ERROR;
    }
    if (targ == TY_ERROR) return TY_ERROR;
    if (is_num) {
        if (targ == TY_STRING) return TY_NUMBER;
        diag_error(n->pos, "num() turns a string into a number, but got a %s", type_name(targ));
    } else {
        if (targ == TY_NUMBER || targ == TY_BOOL) return TY_STRING;
        diag_error(n->pos, "str() turns a number or boolean into a string, but got a %s",
                   type_name(targ));
    }
    return TY_ERROR;
}

static Type check(AstNode *n, int depth)
{
    if (n->check_state == CHECK_DONE) return n->type;
    if (depth > JSONC_MAX_NESTING + JSONC_MAX_DEPTH) {
        /* Only reachable through very long chains of references. */
        if (!depth_reported)
            diag_error(n->pos, "references are chained more than %d levels deep",
                       JSONC_MAX_DEPTH);
        depth_reported = true;
        return TY_ERROR;
    }

    n->check_state = CHECK_IN_PROGRESS;
    n->exp_size = 1;
    n->exp_depth = 1;
    Type t = TY_ERROR;

    switch (n->kind) {
    case AST_OBJECT:
        for (size_t i = 0; i < n->as.object.count; i++) {
            AstNode *v = n->as.object.items[i].value;
            check(v, depth + 1);
            check_limits(v);
        }
        t = TY_OBJECT;
        break;
    case AST_ARRAY:
        for (size_t i = 0; i < n->as.array.count; i++) {
            AstNode *v = n->as.array.items[i];
            check(v, depth + 1);
            check_limits(v);
        }
        t = TY_ARRAY;
        break;
    case AST_STRING: t = TY_STRING; break;
    case AST_NUMBER:
        n->as.number.value = strtod(n->as.number.text, NULL);
        if (isfinite(n->as.number.value)) t = TY_NUMBER;
        else diag_error(n->pos, "number %s is too large (numbers are 64-bit floating point)",
                        n->as.number.text);
        break;
    case AST_BOOL:   t = TY_BOOL; break;
    case AST_NULL:   t = TY_NULL; break;
    case AST_PARAM:  t = TY_STRING; break; /* parameters arrive as text */
    case AST_REF:    t = check_ref(n, depth); break;
    case AST_UNARY:  t = check_unary(n, depth); break;
    case AST_BINARY: t = check_binary(n, depth); break;
    case AST_COND:   t = check_cond(n, depth); break;
    case AST_CALL:   t = check_call(n, depth); break;
    }

    n->type = t;
    n->check_state = CHECK_DONE;
    return t;
}

bool sema_check(AstNode *document)
{
    root = document;
    depth_reported = false;
    limit_reported = false;
    int errors_before = diag_errors;
    build_scopes(document);
    check(document, 0);
    check_limits(document);
    return diag_errors == errors_before;
}
