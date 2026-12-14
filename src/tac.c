/*
 * tac.c - lowering the typed IR to three-address code (see tac.h).
 *
 * Sethi-Ullman ordering: for a binary operator, the operand with the larger
 * label (needs more registers) is generated first. Its result then occupies
 * one register while the cheaper operand is computed, so the expression
 * needs only as many registers as its label says. That means fewer
 * temporaries alive at once, so the register allocator spills less.
 */
#include "tac.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    TacProgram *prog;
    bool sethi_ullman;
} Gen;

static Tac *push(TacProc *p, TacKind kind)
{
    VEC_RESERVE(p->code, p->n, p->cap);
    Tac *t = &p->code[p->n++];
    memset(t, 0, sizeof *t);
    t->kind = kind;
    t->dst = t->a = t->b = t->target = -1;
    return t;
}

static int add_proc(Gen *g, const char *comment)
{
    TacProgram *prog = g->prog;
    VEC_RESERVE(prog->procs, prog->n, prog->cap);
    TacProc *p = &prog->procs[prog->n];
    memset(p, 0, sizeof *p);
    char name[32];
    if (prog->n == 0) snprintf(name, sizeof name, "main");
    else snprintf(name, sizeof name, "p%d", prog->n);
    p->name = xstrdup(name);
    p->comment = xstrdup(comment);
    return prog->n++;
}

static void copy(TacProc *p, int dst, int src)
{
    Tac *t = push(p, TAC_COPY);
    t->dst = dst;
    t->a = src;
}

static void jump(TacProc *p, TacKind kind, int cond, int label)
{
    Tac *t = push(p, kind);
    t->a = cond;
    t->target = label;
}

static void label(TacProc *p, int id)
{
    push(p, TAC_LABEL)->target = id;
}

/* Generate code that computes expression n; returns the temporary holding it.
   (No procedure is created here, so p stays valid.) */
static int gen_expr(Gen *g, TacProc *p, IrNode *n)
{
    switch (n->kind) {
    case IR_CONST: {
        int t = p->ntemps++;
        Tac *i = push(p, TAC_CONST);
        i->dst = t;
        i->ctype = n->type;
        i->num = n->as.c.num;
        i->bval = n->as.c.b;
        if (n->type == TY_STRING) i->str = xstrdup(n->as.c.str);
        return t;
    }
    case IR_PARAM: {
        int t = p->ntemps++;
        Tac *i = push(p, TAC_PARAM);
        i->dst = t;
        i->str = xstrdup(n->as.param);
        return t;
    }
    case IR_UNARY: {
        int a = gen_expr(g, p, n->as.unary.a);
        int t = p->ntemps++;
        Tac *i = push(p, TAC_UNARY);
        i->op = n->as.unary.op;
        i->dst = t;
        i->a = a;
        return t;
    }
    case IR_BINARY: {
        Op op = n->as.binary.op;
        if (op == OP_AND || op == OP_OR) {
            /* Short-circuit:  t = a; if t is decided goto end; t = b; end: */
            int t = p->ntemps++, end = p->nlabels++;
            int a = gen_expr(g, p, n->as.binary.a);
            copy(p, t, a);
            jump(p, op == OP_AND ? TAC_JUMPF : TAC_JUMPT, t, end);
            int b = gen_expr(g, p, n->as.binary.b);
            copy(p, t, b);
            label(p, end);
            return t;
        }
        int a, b;
        if (g->sethi_ullman &&
            ir_sethi_ullman(n->as.binary.b) > ir_sethi_ullman(n->as.binary.a)) {
            b = gen_expr(g, p, n->as.binary.b); /* needier operand first */
            a = gen_expr(g, p, n->as.binary.a);
        } else {
            a = gen_expr(g, p, n->as.binary.a);
            b = gen_expr(g, p, n->as.binary.b);
        }
        int t = p->ntemps++;
        Tac *i = push(p, TAC_BINARY);
        i->op = op;
        i->dst = t;
        i->a = a;
        i->b = b;
        return t;
    }
    case IR_COND: {
        /* t = c ? a : b   becomes two basic blocks joined at `end`. */
        int t = p->ntemps++, other = p->nlabels++, end = p->nlabels++;
        int c = gen_expr(g, p, n->as.cond.c);
        jump(p, TAC_JUMPF, c, other);
        copy(p, t, gen_expr(g, p, n->as.cond.a));
        jump(p, TAC_JUMP, -1, end);
        label(p, other);
        copy(p, t, gen_expr(g, p, n->as.cond.b));
        label(p, end);
        return t;
    }
    default:
        return -1; /* objects and arrays are not expressions */
    }
}

static int gen_container(Gen *g, IrNode *n);

/* Write value n to the output from inside procedure pi. */
static void gen_value(Gen *g, int pi, IrNode *n)
{
    if (n->kind == IR_OBJECT || n->kind == IR_ARRAY) {
        int callee = gen_container(g, n); /* may move g->prog->procs */
        push(&g->prog->procs[pi], TAC_CALL)->target = callee;
        return;
    }
    TacProc *p = &g->prog->procs[pi];
    int t = gen_expr(g, p, n);
    Tac *i = push(p, TAC_EMIT);
    i->a = t;
    i->su = ir_sethi_ullman(n);
}

/* One procedure per object or array; returns its index. */
static int gen_container(Gen *g, IrNode *n)
{
    bool is_object = n->kind == IR_OBJECT;
    char comment[64];
    snprintf(comment, sizeof comment, "%s at %d:%d", is_object ? "object" : "array",
             n->pos.line, n->pos.col);
    int pi = add_proc(g, comment);
    push(&g->prog->procs[pi], is_object ? TAC_OBEGIN : TAC_ABEGIN);
    size_t count = is_object ? n->as.object.count : n->as.array.count;
    for (size_t i = 0; i < count; i++) {
        if (is_object) push(&g->prog->procs[pi], TAC_KEY)->str = xstrdup(n->as.object.keys[i]);
        gen_value(g, pi, is_object ? n->as.object.values[i] : n->as.array.items[i]);
    }
    push(&g->prog->procs[pi], is_object ? TAC_OEND : TAC_AEND);
    return pi;
}

TacProgram *tac_generate(IrModule *m, bool sethi_ullman)
{
    Gen g = {.prog = xcalloc(1, sizeof(TacProgram)), .sethi_ullman = sethi_ullman};
    int main_proc = add_proc(&g, "entry point: writes the document");
    gen_value(&g, main_proc, m->root);
    return g.prog;
}

void tac_free(TacProgram *p)
{
    if (!p) return;
    for (int i = 0; i < p->n; i++) {
        TacProc *proc = &p->procs[i];
        for (int j = 0; j < proc->n; j++) free(proc->code[j].str);
        free(proc->code);
        free(proc->name);
        free(proc->comment);
    }
    free(p->procs);
    free(p);
}

/* ------------------------------------------------------------ helpers */

int tac_uses(const Tac *t, int uses[2])
{
    switch (t->kind) {
    case TAC_COPY:
    case TAC_UNARY:
    case TAC_JUMPF:
    case TAC_JUMPT:
    case TAC_EMIT:
        uses[0] = t->a;
        return 1;
    case TAC_BINARY:
        uses[0] = t->a;
        uses[1] = t->b;
        return 2;
    default:
        return 0;
    }
}

int tac_def(const Tac *t)
{
    switch (t->kind) {
    case TAC_CONST:
    case TAC_PARAM:
    case TAC_COPY:
    case TAC_UNARY:
    case TAC_BINARY:
        return t->dst;
    default:
        return -1;
    }
}

bool tac_is_pure(const Tac *t)
{
    switch (t->kind) {
    case TAC_CONST:
    case TAC_COPY:
    case TAC_BINARY:
        return true;
    case TAC_UNARY:
        return t->op != OP_NUM;
    default:
        return false;
    }
}

void tac_compact(TacProc *p)
{
    int j = 0;
    for (int i = 0; i < p->n; i++)
        if (p->code[i].kind != TAC_NOP) p->code[j++] = p->code[i];
    p->n = j;
}

/* -------------------------------------------------------------- print */

void tac_print_instr(FILE *out, const Tac *t)
{
    char buf[40];
    switch (t->kind) {
    case TAC_CONST:
        fprintf(out, "t%d = ", t->dst);
        if (t->ctype == TY_NUMBER) {
            format_number(buf, sizeof buf, t->num);
            fputs(buf, out);
        } else if (t->ctype == TY_STRING) {
            fput_json_string(out, t->str);
        } else if (t->ctype == TY_BOOL) {
            fputs(t->bval ? "true" : "false", out);
        } else {
            fputs("null", out);
        }
        break;
    case TAC_PARAM:  fprintf(out, "t%d = param \"%s\"", t->dst, t->str); break;
    case TAC_COPY:   fprintf(out, "t%d = t%d", t->dst, t->a); break;
    case TAC_UNARY:
        if (t->op == OP_NUM || t->op == OP_STR)
            fprintf(out, "t%d = %s(t%d)", t->dst, op_symbol(t->op), t->a);
        else
            fprintf(out, "t%d = %st%d", t->dst, op_symbol(t->op), t->a);
        break;
    case TAC_BINARY:
        fprintf(out, "t%d = t%d %s t%d", t->dst, t->a, op_symbol(t->op), t->b);
        break;
    case TAC_LABEL:  fprintf(out, "L%d:", t->target); break;
    case TAC_JUMP:   fprintf(out, "goto L%d", t->target); break;
    case TAC_JUMPF:  fprintf(out, "iffalse t%d goto L%d", t->a, t->target); break;
    case TAC_JUMPT:  fprintf(out, "iftrue t%d goto L%d", t->a, t->target); break;
    case TAC_OBEGIN: fputs("begin object", out); break;
    case TAC_OEND:   fputs("end object", out); break;
    case TAC_ABEGIN: fputs("begin array", out); break;
    case TAC_AEND:   fputs("end array", out); break;
    case TAC_KEY:
        fputs("key ", out);
        fput_json_string(out, t->str);
        break;
    case TAC_EMIT:
        fprintf(out, "emit t%d", t->a);
        if (t->su > 0) fprintf(out, "        ; Sethi-Ullman label %d", t->su);
        break;
    case TAC_CALL:   fprintf(out, "call p%d", t->target); break;
    case TAC_NOP:    fputs("nop", out); break;
    }
}

void tac_print(FILE *out, const TacProgram *p)
{
    for (int i = 0; i < p->n; i++) {
        const TacProc *proc = &p->procs[i];
        fprintf(out, "proc %s    ; %s\n", proc->name, proc->comment);
        for (int j = 0; j < proc->n; j++) {
            const Tac *t = &proc->code[j];
            if (t->kind == TAC_LABEL) fprintf(out, "%4d  ", j);
            else fprintf(out, "%4d      ", j);
            tac_print_instr(out, t);
            fputc('\n', out);
        }
        fputc('\n', out);
    }
}
