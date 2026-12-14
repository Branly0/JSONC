/*
 * codegen.c - from allocated three-address code to JSM assembly.
 *
 * Every procedure looks like this:
 *
 *     proc p1                ; object at 3:5
 *         enter 2            ; prologue: activation record with 2 slots
 *         ...body...
 *         leave              ; epilogue: drop the activation record
 *         ret
 *     endproc
 *
 * A temporary in a register is used directly. A spilled temporary lives in
 * a frame slot [fp+n]: it is loaded into a scratch register before use (ld)
 * and stored back after it is computed (st).
 *
 * Peephole optimisation: "st [fp+0], r2" directly followed by
 * "ld r2, [fp+0]" reloads a value that is still in r2, so the load is
 * dropped (or becomes a mov if another register needs the value). It only
 * looks at the instruction just emitted; a label in between stops it,
 * because a jump may arrive at the label with other values in the registers.
 */
#include "codegen.h"
#include "regalloc.h"

#include <stdarg.h>
#include <stdlib.h>

typedef struct {
    StrBuf *out;
    const RegAlloc *ra;
    int k;
    int pi;
    int count; /* instructions emitted */
    bool peephole;
    int st_slot, st_reg; /* the instruction just emitted was "st [fp+st_slot], r<st_reg>" (-1: it was not) */
    int reloads_removed;
} Ctx;

/* Emit one instruction line (any length: string constants can be long). */
static void ins(Ctx *c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void ins(Ctx *c, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    char *buf = xmalloc((size_t)n + 1);
    va_start(ap, fmt);
    vsnprintf(buf, (size_t)n + 1, fmt, ap);
    va_end(ap);
    sb_printf(c->out, "    %s\n", buf);
    free(buf);
    c->count++;
    c->st_slot = -1; /* store() sets it again right after its own "st" */
}

static int scratch(const Ctx *c, int which) { return c->k - 2 + which; }

/* Register holding temporary t, loading it from its slot if spilled. */
static int use(Ctx *c, int t, int which)
{
    int loc = c->ra->loc[t];
    if (loc >= 0) return loc;
    int r = scratch(c, which);
    int slot = -1 - loc;
    if (c->peephole && slot == c->st_slot) {
        c->reloads_removed++;
        if (r != c->st_reg) ins(c, "mov r%d, r%d", r, c->st_reg);
        return r;
    }
    ins(c, "ld r%d, [fp+%d]", r, slot);
    return r;
}

/* Register to compute temporary t into. */
static int dest(const Ctx *c, int t)
{
    int loc = c->ra->loc[t];
    return loc >= 0 ? loc : scratch(c, 0);
}

/* After computing t into r: store it if t lives in the frame. */
static void store(Ctx *c, int t, int r)
{
    int loc = c->ra->loc[t];
    if (loc < 0) {
        ins(c, "st [fp+%d], r%d", -1 - loc, r);
        c->st_slot = -1 - loc;
        c->st_reg = r;
    }
}

static void quoted(StrBuf *sb, const char *s)
{
    sb_put_json_string(sb, s);
}

static void gen_instr(Ctx *c, const Tac *t)
{
    char num[40];
    StrBuf q = {0};
    switch (t->kind) {
    case TAC_CONST: {
        int d = dest(c, t->dst);
        if (t->ctype == TY_NUMBER) {
            format_number(num, sizeof num, t->num);
            ins(c, "li r%d, %s", d, num);
        } else if (t->ctype == TY_STRING) {
            quoted(&q, t->str);
            ins(c, "ls r%d, %s", d, q.data);
        } else if (t->ctype == TY_BOOL) {
            ins(c, "lb r%d, %s", d, t->bval ? "true" : "false");
        } else {
            ins(c, "ln r%d", d);
        }
        store(c, t->dst, d);
        break;
    }
    case TAC_PARAM: {
        int d = dest(c, t->dst);
        quoted(&q, t->str);
        ins(c, "param r%d, %s", d, q.data);
        store(c, t->dst, d);
        break;
    }
    case TAC_COPY: {
        int s = use(c, t->a, 0);
        int loc = c->ra->loc[t->dst];
        if (loc >= 0) {
            if (loc != s) ins(c, "mov r%d, r%d", loc, s);
        } else {
            store(c, t->dst, s);
        }
        break;
    }
    case TAC_UNARY: {
        int s = use(c, t->a, 0);
        int d = dest(c, t->dst);
        ins(c, "%s r%d, r%d", op_mnemonic(t->op), d, s);
        store(c, t->dst, d);
        break;
    }
    case TAC_BINARY: {
        int a = use(c, t->a, 0);
        int b = use(c, t->b, 1);
        int d = dest(c, t->dst);
        ins(c, "%s r%d, r%d, r%d", op_mnemonic(t->op), d, a, b);
        store(c, t->dst, d);
        break;
    }
    case TAC_LABEL:
        sb_printf(c->out, "  L%d_%d:\n", c->pi, t->target);
        c->st_slot = -1; /* control can arrive here from a jump */
        break;
    case TAC_JUMP:
        ins(c, "jmp L%d_%d", c->pi, t->target);
        break;
    case TAC_JUMPF:
    case TAC_JUMPT: {
        int s = use(c, t->a, 0);
        ins(c, "%s r%d, L%d_%d", t->kind == TAC_JUMPF ? "jf" : "jt", s, c->pi, t->target);
        break;
    }
    case TAC_OBEGIN: ins(c, "obegin"); break;
    case TAC_OEND:   ins(c, "oend"); break;
    case TAC_ABEGIN: ins(c, "abegin"); break;
    case TAC_AEND:   ins(c, "aend"); break;
    case TAC_KEY:
        quoted(&q, t->str);
        ins(c, "key %s", q.data);
        break;
    case TAC_EMIT: {
        int s = use(c, t->a, 0);
        ins(c, "emit r%d", s);
        break;
    }
    case TAC_CALL:
        ins(c, "call p%d", t->target);
        break;
    case TAC_NOP:
        break;
    }
    sb_free(&q);
}

void codegen_program(StrBuf *out, const TacProgram *p, int k, bool peephole,
                     const char *source, CodegenStats *stats)
{
    sb_puts(out, "; JSM assembly generated by jsonc\n; source: ");
    sb_puts(out, source);
    sb_printf(out, "\n.registers %d\n", k);

    for (int pi = 0; pi < p->n; pi++) {
        const TacProc *proc = &p->procs[pi];
        RegAlloc *ra = regalloc_proc(proc, k);
        Ctx c = {.out = out, .ra = ra, .k = k, .pi = pi, .peephole = peephole, .st_slot = -1};

        sb_printf(out, "\nproc %s    ; %s\n", proc->name, proc->comment);
        sb_printf(out, "    ; registers used: %d of %d, spilled temporaries: %d\n",
                  ra->regs_used, k - 2, ra->spills);
        ins(&c, "enter %d", ra->nslots);
        for (int i = 0; i < proc->n; i++) gen_instr(&c, &proc->code[i]);
        ins(&c, "leave");
        ins(&c, pi == 0 ? "halt" : "ret");
        sb_puts(out, "endproc\n");

        if (stats) {
            stats->procs++;
            stats->instructions += c.count;
            stats->spills += ra->spills;
            stats->slots += ra->nslots;
            stats->reloads_removed += c.reloads_removed;
            if (ra->regs_used > stats->max_regs) stats->max_regs = ra->regs_used;
        }
        regalloc_free(ra);
    }
}
