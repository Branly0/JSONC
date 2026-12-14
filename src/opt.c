/*
 * opt.c - optimisations on three-address code (see opt.h).
 */
#include "opt.h"
#include "cfg.h"
#include "eval.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ================================================ local value numbering
 *
 * Inside one basic block, every computed value gets a "value number" (VN).
 * Two instructions that apply the same operator to the same value numbers
 * compute the same value, so the second can copy the first's result.
 * holder[vn] is a temporary that currently holds that value (or -1 if it
 * was overwritten since).
 */

typedef struct {
    TacKind kind;
    Op op;
    int a, b;          /* operand VNs                   */
    Type ctype;        /* constants                     */
    uint64_t numbits;  /* the number's exact bit pattern */
    bool bval;
    const char *str;   /* string constant or PARAM name */
    int vn;            /* -1 = empty slot               */
} VnEntry;

typedef struct {
    /* per temporary, valid when stamp[t] == block */
    int *stamp, *vn_of;
    int block;
    /* per value number */
    int *holder;
    bool *is_const;
    Value *cval;
    int nvn, vncap;
    /* hash table of expressions */
    VnEntry *table;
    size_t tcap;
} Lvn;

static uint64_t num_bits(double d)
{
    uint64_t u;
    memcpy(&u, &d, sizeof u);
    return u;
}

static uint64_t entry_hash(const VnEntry *e)
{
    uint64_t h = (uint64_t)e->kind * 31 + (uint64_t)e->op;
    h = h * 1000003 + (uint64_t)(uint32_t)e->a;
    h = h * 1000003 + (uint64_t)(uint32_t)e->b;
    h = h * 1000003 + (uint64_t)e->ctype;
    h ^= e->numbits + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    h = h * 31 + e->bval;
    if (e->str)
        for (const char *s = e->str; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ULL;
    return h;
}

static bool entry_equal(const VnEntry *x, const VnEntry *y)
{
    if (x->kind != y->kind || x->op != y->op || x->a != y->a || x->b != y->b ||
        x->ctype != y->ctype || x->numbits != y->numbits || x->bval != y->bval)
        return false;
    if (!x->str || !y->str) return x->str == y->str;
    return strcmp(x->str, y->str) == 0;
}

static int new_vn(Lvn *l)
{
    if (l->nvn >= l->vncap) {
        l->vncap = l->vncap ? l->vncap * 2 : 64;
        l->holder = xrealloc(l->holder, (size_t)l->vncap * sizeof(int));
        l->is_const = xrealloc(l->is_const, (size_t)l->vncap * sizeof(bool));
        l->cval = xrealloc(l->cval, (size_t)l->vncap * sizeof(Value));
    }
    l->holder[l->nvn] = -1;
    l->is_const[l->nvn] = false;
    return l->nvn++;
}

/* The VN of temporary t; a temporary defined outside this block gets a
   fresh VN that it holds itself. */
static int vn_of(Lvn *l, int t)
{
    if (l->stamp[t] == l->block) return l->vn_of[t];
    int v = new_vn(l);
    l->holder[v] = t;
    l->stamp[t] = l->block;
    l->vn_of[t] = v;
    return v;
}

/* Temporary t now holds value v. Whatever t held before is lost. */
static void define(Lvn *l, int t, int v)
{
    if (l->stamp[t] == l->block) {
        int old = l->vn_of[t];
        if (l->holder[old] == t) l->holder[old] = -1;
    }
    l->stamp[t] = l->block;
    l->vn_of[t] = v;
    if (l->holder[v] < 0) l->holder[v] = t;
}

/* Copy propagation: read the value from its holder.
   Constants are the exception: reusing the temporary that already holds a
   constant would keep that temporary alive (and in a register) until its
   last use, which causes spills; loading the constant again costs one
   instruction, a spill costs a store and a load. So a constant is never
   shared ("rematerialisation"), but it keeps its value number, so folding
   and CSE of expressions that use it still work. */
static int canonical(Lvn *l, int t, OptStats *st)
{
    int v = vn_of(l, t);
    if (l->is_const[v]) return t;
    int h = l->holder[v];
    if (h >= 0 && h != t) {
        st->copies++;
        return h;
    }
    return t;
}

/* Find e in the table; if absent, insert it with a new VN. */
static int lookup_or_insert(Lvn *l, VnEntry *e, bool *found)
{
    size_t i = (size_t)entry_hash(e) & (l->tcap - 1);
    while (l->table[i].vn >= 0) {
        if (entry_equal(&l->table[i], e)) {
            *found = true;
            return l->table[i].vn;
        }
        i = (i + 1) & (l->tcap - 1);
    }
    *found = false;
    e->vn = new_vn(l);
    l->table[i] = *e;
    return e->vn;
}

static void make_copy(Tac *t, int src)
{
    free(t->str);
    t->str = NULL;
    t->kind = TAC_COPY;
    t->a = src;
    t->b = -1;
}

static void make_const(Tac *t, const Value *v, bool owns_string)
{
    t->kind = TAC_CONST;
    t->a = t->b = -1;
    t->ctype = v->type;
    t->num = v->num;
    t->bval = v->b;
    free(t->str);
    t->str = NULL;
    if (v->type == TY_STRING) t->str = owns_string ? (char *)v->str : xstrdup(v->str);
}

static Value const_of_tac(const Tac *t)
{
    return (Value){.type = t->ctype, .num = t->num, .b = t->bval, .str = t->str};
}

/* Value-number one constant instruction (after any folding). */
static void lvn_const(Lvn *l, Tac *t)
{
    VnEntry e = {.kind = TAC_CONST, .ctype = t->ctype, .bval = t->bval, .a = -1, .b = -1};
    if (t->ctype == TY_NUMBER) e.numbits = num_bits(t->num);
    if (t->ctype == TY_STRING) e.str = t->str;
    bool found;
    int v = lookup_or_insert(l, &e, &found);
    if (!found) {
        l->is_const[v] = true;
        l->cval[v] = const_of_tac(t);
    }
    /* No make_copy here: constants are rematerialised (see canonical). */
    define(l, t->dst, v);
}

static int lvn_block(TacProc *p, int first, int last, Lvn *l, OptStats *st)
{
    int changes = 0;
    l->nvn = 0;
    size_t need = (size_t)(last - first + 1) * 2 + 16;
    l->tcap = 16;
    while (l->tcap < need) l->tcap *= 2;
    l->table = xrealloc(l->table, l->tcap * sizeof(VnEntry));
    for (size_t i = 0; i < l->tcap; i++) l->table[i].vn = -1;

    for (int i = first; i <= last; i++) {
        Tac *t = &p->code[i];
        int before = st->cse + st->copies + st->folds + st->branches;
        switch (t->kind) {
        case TAC_CONST:
            lvn_const(l, t);
            break;
        case TAC_PARAM: {
            VnEntry e = {.kind = TAC_PARAM, .str = t->str, .a = -1, .b = -1};
            bool found;
            int v = lookup_or_insert(l, &e, &found);
            if (found && l->holder[v] >= 0 && l->holder[v] != t->dst) {
                make_copy(t, l->holder[v]);
                st->cse++;
            }
            define(l, t->dst, v);
            break;
        }
        case TAC_COPY: {
            t->a = canonical(l, t->a, st);
            if (t->a == t->dst) { /* t = t */
                t->kind = TAC_NOP;
                changes++;
                break;
            }
            int v = vn_of(l, t->a);
            if (l->is_const[v]) { /* t = (a temporary holding 5)  ->  t = 5 */
                make_const(t, &l->cval[v], false);
                st->copies++;
                lvn_const(l, t);
                break;
            }
            define(l, t->dst, v);
            break;
        }
        case TAC_UNARY:
        case TAC_BINARY: {
            t->a = canonical(l, t->a, st);
            if (t->kind == TAC_BINARY) t->b = canonical(l, t->b, st);
            int va = vn_of(l, t->a), vb = t->kind == TAC_BINARY ? vn_of(l, t->b) : -1;
            /* Constant folding with the same evaluator the VM uses. */
            if (l->is_const[va] && (vb < 0 || l->is_const[vb])) {
                Value out;
                if (eval_op(t->op, &l->cval[va], vb >= 0 ? &l->cval[vb] : NULL, &out) == EVAL_OK) {
                    bool owns = out.type == TY_STRING && (t->op == OP_CAT || t->op == OP_STR);
                    make_const(t, &out, owns);
                    st->folds++;
                    lvn_const(l, t);
                    break;
                }
            }
            if (vb >= 0 && op_is_commutative(t->op) && va > vb) {
                int tmp = va; va = vb; vb = tmp; /* a+b and b+a are the same value */
            }
            VnEntry e = {.kind = t->kind, .op = t->op, .a = va, .b = vb};
            bool found;
            int v = lookup_or_insert(l, &e, &found);
            if (found && l->holder[v] >= 0 && l->holder[v] != t->dst) {
                make_copy(t, l->holder[v]);
                st->cse++;
            }
            define(l, t->dst, v);
            break;
        }
        case TAC_JUMPF:
        case TAC_JUMPT: {
            t->a = canonical(l, t->a, st);
            int v = vn_of(l, t->a);
            if (l->is_const[v] && l->cval[v].type == TY_BOOL) {
                bool taken = l->cval[v].b == (t->kind == TAC_JUMPT);
                if (taken) t->kind = TAC_JUMP;
                else t->kind = TAC_NOP;
                t->a = -1;
                st->branches++;
            }
            break;
        }
        case TAC_EMIT:
            t->a = canonical(l, t->a, st);
            break;
        default:
            break;
        }
        if (st->cse + st->copies + st->folds + st->branches != before) changes++;
    }
    return changes;
}

static int lvn_proc(TacProc *p, OptStats *st)
{
    Cfg *c = cfg_build(p);
    Lvn l = {0};
    l.stamp = xmalloc((size_t)(p->ntemps + 1) * sizeof(int));
    l.vn_of = xmalloc((size_t)(p->ntemps + 1) * sizeof(int));
    for (int t = 0; t < p->ntemps; t++) l.stamp[t] = -1;
    int changes = 0;
    for (int b = 0; b < c->n; b++) {
        l.block = b;
        changes += lvn_block(p, c->blocks[b].first, c->blocks[b].last, &l, st);
    }
    free(l.stamp);
    free(l.vn_of);
    free(l.holder);
    free(l.is_const);
    free(l.cval);
    free(l.table);
    cfg_free(c);
    return changes;
}

/* =============================== unreachable code and jump simplification */

static void delete_instr(Tac *t)
{
    free(t->str);
    t->str = NULL;
    t->kind = TAC_NOP;
}

static int simplify_proc(TacProc *p, OptStats *st)
{
    int changes = 0;

    /* Blocks the entry cannot reach can never run. */
    Cfg *c = cfg_build(p);
    for (int b = 0; b < c->n; b++) {
        if (c->blocks[b].reachable) continue;
        for (int i = c->blocks[b].first; i <= c->blocks[b].last; i++) {
            if (p->code[i].kind != TAC_LABEL) st->unreachable++;
            delete_instr(&p->code[i]);
            changes++;
        }
    }
    cfg_free(c);

    /* A jump to the very next instruction does nothing. */
    for (int i = 0; i < p->n; i++) {
        Tac *t = &p->code[i];
        if (t->kind != TAC_JUMP && t->kind != TAC_JUMPF && t->kind != TAC_JUMPT) continue;
        for (int j = i + 1; j < p->n; j++) {
            if (p->code[j].kind == TAC_NOP) continue;
            if (p->code[j].kind != TAC_LABEL) break;
            if (p->code[j].target == t->target) {
                delete_instr(t);
                st->jumps++;
                changes++;
                break;
            }
        }
    }

    /* A label nobody jumps to only splits blocks. */
    int *refs = xcalloc((size_t)p->nlabels + 1, sizeof(int));
    for (int i = 0; i < p->n; i++) {
        TacKind k = p->code[i].kind;
        if (k == TAC_JUMP || k == TAC_JUMPF || k == TAC_JUMPT) refs[p->code[i].target]++;
    }
    for (int i = 0; i < p->n; i++) {
        if (p->code[i].kind == TAC_LABEL && refs[p->code[i].target] == 0) {
            delete_instr(&p->code[i]);
            st->jumps++;
            changes++;
        }
    }
    free(refs);
    tac_compact(p);
    return changes;
}

/* =================================================== dead-code elimination */

static int dce_proc(TacProc *p, OptStats *st)
{
    Cfg *c = cfg_build(p);
    Liveness *lv = liveness_compute(p, c);
    bool *live = xcalloc((size_t)p->ntemps + 1, sizeof(bool));
    int changes = 0;

    for (int b = 0; b < c->n; b++) {
        /* Start with what is live after the block, then walk backwards. */
        memset(live, 0, (size_t)p->ntemps * sizeof(bool));
        const uint64_t *out = lv->out + (size_t)b * lv->words;
        for (int g = 0; g < lv->nglobal; g++)
            if (live_get(out, g)) live[lv->temp_of[g]] = true;

        for (int i = c->blocks[b].last; i >= c->blocks[b].first; i--) {
            Tac *t = &p->code[i];
            int d = tac_def(t);
            if (d >= 0 && !live[d] && tac_is_pure(t)) {
                delete_instr(t); /* nobody reads this value */
                st->dead++;
                changes++;
                continue;
            }
            if (d >= 0) live[d] = false;
            int uses[2], nu = tac_uses(t, uses);
            for (int k = 0; k < nu; k++) live[uses[k]] = true;
        }
    }
    free(live);
    liveness_free(lv);
    cfg_free(c);
    tac_compact(p);
    return changes;
}

void opt_program(TacProgram *p, OptStats *stats)
{
    for (int i = 0; i < p->n; i++) {
        TacProc *proc = &p->procs[i];
        for (int round = 0; round < 10; round++) {
            int changes = lvn_proc(proc, stats);
            tac_compact(proc);
            changes += simplify_proc(proc, stats);
            changes += dce_proc(proc, stats);
            if (changes == 0) break;
        }
    }
}
