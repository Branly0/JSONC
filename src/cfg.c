/*
 * cfg.c - basic blocks, control-flow graph, liveness (see cfg.h).
 */
#include "cfg.h"

#include <stdlib.h>
#include <string.h>

static bool is_jump(TacKind k) { return k == TAC_JUMP || k == TAC_JUMPF || k == TAC_JUMPT; }

Cfg *cfg_build(const TacProc *p)
{
    Cfg *c = xcalloc(1, sizeof *c);
    c->block_of = xcalloc((size_t)p->n, sizeof(int));
    if (p->n == 0) return c;

    /* Leaders: the first instruction, every label (a jump may land there),
       and every instruction right after a jump. */
    bool *leader = xcalloc((size_t)p->n, sizeof(bool));
    leader[0] = true;
    int *label_at = xmalloc((size_t)(p->nlabels + 1) * sizeof(int));
    for (int i = 0; i < p->nlabels; i++) label_at[i] = -1;
    for (int i = 0; i < p->n; i++) {
        const Tac *t = &p->code[i];
        if (t->kind == TAC_LABEL) {
            leader[i] = true;
            label_at[t->target] = i;
        }
        if (is_jump(t->kind) && i + 1 < p->n) leader[i + 1] = true;
    }

    int cap = 0;
    for (int i = 0; i < p->n; i++) {
        if (leader[i]) {
            VEC_RESERVE(c->blocks, c->n, cap);
            c->blocks[c->n++] = (BasicBlock){.first = i, .last = i};
        }
        c->blocks[c->n - 1].last = i;
        c->block_of[i] = c->n - 1;
    }

    /* Edges: a jump goes to its label's block; anything but an
       unconditional jump may also fall through to the next block. */
    for (int b = 0; b < c->n; b++) {
        BasicBlock *bb = &c->blocks[b];
        const Tac *last = &p->code[bb->last];
        if (is_jump(last->kind) && label_at[last->target] >= 0)
            bb->succ[bb->nsucc++] = c->block_of[label_at[last->target]];
        if (last->kind != TAC_JUMP && b + 1 < c->n) {
            if (bb->nsucc == 0 || bb->succ[0] != b + 1) bb->succ[bb->nsucc++] = b + 1;
        }
    }

    /* Reachability from the entry block (blocks are in forward order and
       every edge points forward, so one pass is enough). */
    c->blocks[0].reachable = true;
    for (int b = 0; b < c->n; b++)
        if (c->blocks[b].reachable)
            for (int s = 0; s < c->blocks[b].nsucc; s++) c->blocks[c->blocks[b].succ[s]].reachable = true;

    free(leader);
    free(label_at);
    return c;
}

void cfg_free(Cfg *c)
{
    if (!c) return;
    free(c->blocks);
    free(c->block_of);
    free(c);
}

/* ----------------------------------------------------------- liveness */

Liveness *liveness_compute(const TacProc *p, const Cfg *c)
{
    Liveness *l = xcalloc(1, sizeof *l);
    int nt = p->ntemps;
    l->global_of = xmalloc((size_t)(nt + 1) * sizeof(int));
    l->temp_of = xmalloc((size_t)(nt + 1) * sizeof(int));

    /* A temporary is global if it is used in a block where it is not
       defined before that use. */
    int *def_block = xmalloc((size_t)(nt + 1) * sizeof(int));
    for (int t = 0; t < nt; t++) {
        l->global_of[t] = -1;
        def_block[t] = -1;
    }
    for (int b = 0; b < c->n; b++) {
        for (int i = c->blocks[b].first; i <= c->blocks[b].last; i++) {
            int uses[2], nu = tac_uses(&p->code[i], uses);
            for (int k = 0; k < nu; k++) {
                int t = uses[k];
                if (def_block[t] != b && l->global_of[t] < 0) {
                    l->global_of[t] = l->nglobal;
                    l->temp_of[l->nglobal++] = t;
                }
            }
            int d = tac_def(&p->code[i]);
            if (d >= 0) def_block[d] = b;
        }
    }
    free(def_block);

    l->words = (l->nglobal + 63) / 64;
    if (l->words == 0) l->words = 1;
    size_t setsize = (size_t)c->n * (size_t)l->words;
    l->in = xcalloc(setsize ? setsize : 1, sizeof(uint64_t));
    l->out = xcalloc(setsize ? setsize : 1, sizeof(uint64_t));
    uint64_t *use = xcalloc(setsize ? setsize : 1, sizeof(uint64_t));
    uint64_t *def = xcalloc(setsize ? setsize : 1, sizeof(uint64_t));

    /* uses(B): read before written in B; defs(B): written in B. */
    for (int b = 0; b < c->n; b++) {
        uint64_t *u = use + (size_t)b * l->words, *d = def + (size_t)b * l->words;
        for (int i = c->blocks[b].first; i <= c->blocks[b].last; i++) {
            int uses[2], nu = tac_uses(&p->code[i], uses);
            for (int k = 0; k < nu; k++) {
                int g = l->global_of[uses[k]];
                if (g >= 0 && !live_get(d, g)) u[g / 64] |= 1ULL << (g % 64);
            }
            int dt = tac_def(&p->code[i]);
            if (dt >= 0 && l->global_of[dt] >= 0) {
                int g = l->global_of[dt];
                d[g / 64] |= 1ULL << (g % 64);
            }
        }
    }

    /* Iterate backwards until nothing changes. */
    bool changed = true;
    while (changed) {
        changed = false;
        for (int b = c->n - 1; b >= 0; b--) {
            uint64_t *in = l->in + (size_t)b * l->words, *out = l->out + (size_t)b * l->words;
            uint64_t *u = use + (size_t)b * l->words, *d = def + (size_t)b * l->words;
            for (int w = 0; w < l->words; w++) {
                uint64_t o = 0;
                for (int s = 0; s < c->blocks[b].nsucc; s++)
                    o |= l->in[(size_t)c->blocks[b].succ[s] * l->words + w];
                uint64_t i = u[w] | (o & ~d[w]);
                if (o != out[w] || i != in[w]) changed = true;
                out[w] = o;
                in[w] = i;
            }
        }
    }
    free(use);
    free(def);
    return l;
}

void liveness_free(Liveness *l)
{
    if (!l) return;
    free(l->global_of);
    free(l->temp_of);
    free(l->in);
    free(l->out);
    free(l);
}

/* ------------------------------------------------------------- printing */

void cfg_print(FILE *out, const TacProgram *prog)
{
    for (int pi = 0; pi < prog->n; pi++) {
        const TacProc *p = &prog->procs[pi];
        Cfg *c = cfg_build(p);
        fprintf(out, "proc %s    ; %s, %d basic block%s\n", p->name, p->comment, c->n,
                c->n == 1 ? "" : "s");
        for (int b = 0; b < c->n; b++) {
            const BasicBlock *bb = &c->blocks[b];
            fprintf(out, "  B%d  (instructions %d-%d)  ->", b, bb->first, bb->last);
            if (bb->nsucc == 0) fputs(" exit", out);
            for (int s = 0; s < bb->nsucc; s++) fprintf(out, " B%d", bb->succ[s]);
            fputc('\n', out);
            for (int i = bb->first; i <= bb->last; i++) {
                fputs("        ", out);
                tac_print_instr(out, &p->code[i]);
                fputc('\n', out);
            }
        }
        fputc('\n', out);
        cfg_free(c);
    }
}

static void dot_escape(FILE *out, const char *s)
{
    for (; *s; s++) {
        if (*s == '"' || *s == '\\' || *s == '{' || *s == '}' || *s == '<' || *s == '>' || *s == '|')
            fputc('\\', out);
        fputc(*s, out);
    }
}

void cfg_dot(FILE *out, const TacProgram *prog)
{
    fputs("digraph cfg {\n  node [shape=record, fontname=\"monospace\"];\n", out);
    for (int pi = 0; pi < prog->n; pi++) {
        const TacProc *p = &prog->procs[pi];
        Cfg *c = cfg_build(p);
        fprintf(out, "  subgraph cluster_%s {\n    label=\"%s\";\n", p->name, p->name);
        for (int b = 0; b < c->n; b++) {
            fprintf(out, "    %s_B%d [label=\"{B%d", p->name, b, b);
            for (int i = c->blocks[b].first; i <= c->blocks[b].last; i++) {
                char *text = NULL;
                size_t len = 0;
                FILE *mem = open_memstream(&text, &len);
                tac_print_instr(mem, &p->code[i]);
                fclose(mem);
                fputs("|", out);
                dot_escape(out, text);
                free(text);
            }
            fputs("}\"];\n", out);
        }
        for (int b = 0; b < c->n; b++)
            for (int s = 0; s < c->blocks[b].nsucc; s++)
                fprintf(out, "    %s_B%d -> %s_B%d;\n", p->name, b, p->name, c->blocks[b].succ[s]);
        fputs("  }\n", out);
        cfg_free(c);
    }
    fputs("}\n", out);
}
