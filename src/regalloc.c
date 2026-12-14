/*
 * regalloc.c - linear-scan register allocation (see regalloc.h).
 *
 * Based on Poletto and Sarkar, "Linear Scan Register Allocation" (1999).
 * Because every jump in our code goes forward, an interval from the first
 * to the last point where a temporary is defined, used or live is exact
 * enough, and no loops have to be considered.
 */
#include "regalloc.h"
#include "cfg.h"

#include <limits.h>
#include <stdlib.h>

typedef struct {
    int temp, start, end;
} Interval;

static int by_start(const void *x, const void *y)
{
    const Interval *a = x, *b = y;
    if (a->start != b->start) return a->start < b->start ? -1 : 1;
    return a->temp - b->temp;
}

RegAlloc *regalloc_proc(const TacProc *p, int k)
{
    int nt = p->ntemps;
    RegAlloc *ra = xcalloc(1, sizeof *ra);
    ra->loc = xmalloc((size_t)(nt + 1) * sizeof(int));
    int *start = xmalloc((size_t)(nt + 1) * sizeof(int));
    int *end = xmalloc((size_t)(nt + 1) * sizeof(int));
    for (int t = 0; t < nt; t++) {
        ra->loc[t] = INT_MIN;
        start[t] = INT_MAX;
        end[t] = -1;
    }

#define EXTEND(t, pos)                                \
    do {                                              \
        if ((pos) < start[t]) start[t] = (pos);       \
        if ((pos) > end[t]) end[t] = (pos);           \
    } while (0)

    /* 1. Live intervals: every definition, every use, and every block the
          temporary is live into or out of. */
    Cfg *c = cfg_build(p);
    Liveness *lv = liveness_compute(p, c);
    for (int b = 0; b < c->n; b++) {
        const uint64_t *in = lv->in + (size_t)b * lv->words;
        const uint64_t *out = lv->out + (size_t)b * lv->words;
        for (int g = 0; g < lv->nglobal; g++) {
            if (live_get(in, g)) EXTEND(lv->temp_of[g], c->blocks[b].first);
            if (live_get(out, g)) EXTEND(lv->temp_of[g], c->blocks[b].last);
        }
    }
    int *calls = NULL, ncalls = 0, callcap = 0;
    for (int i = 0; i < p->n; i++) {
        const Tac *t = &p->code[i];
        int uses[2], nu = tac_uses(t, uses);
        for (int u = 0; u < nu; u++) EXTEND(uses[u], i);
        int d = tac_def(t);
        if (d >= 0) EXTEND(d, i);
        if (t->kind == TAC_CALL) {
            VEC_RESERVE(calls, ncalls, callcap);
            calls[ncalls++] = i;
        }
    }
    liveness_free(lv);
    cfg_free(c);

    Interval *iv = xmalloc((size_t)(nt + 1) * sizeof *iv);
    int niv = 0;
    for (int t = 0; t < nt; t++)
        if (end[t] >= 0) iv[niv++] = (Interval){t, start[t], end[t]};
    qsort(iv, (size_t)niv, sizeof *iv, by_start);

    /* 2. Linear scan over the intervals. */
    int nregs = k - 2; /* r(k-2) and r(k-1) are scratch */
    Interval *active = xmalloc((size_t)(nregs + 1) * sizeof *active);
    int nactive = 0;
    bool *reg_free = xmalloc((size_t)nregs * sizeof(bool));
    for (int r = 0; r < nregs; r++) reg_free[r] = true;

    for (int i = 0; i < niv; i++) {
        Interval cur = iv[i];

        /* Live across a call: caller-saved registers would be clobbered. */
        bool crosses_call = false;
        for (int j = 0; j < ncalls && calls[j] < cur.end; j++)
            if (calls[j] > cur.start) crosses_call = true;
        if (crosses_call) {
            ra->loc[cur.temp] = -1 - ra->nslots++;
            ra->spills++;
            continue;
        }

        /* Expire intervals that ended: their registers are free again. An
           interval ending where cur starts can share its register, because
           an instruction reads its operands before writing its result. */
        for (int j = 0; j < nactive;) {
            if (active[j].end <= cur.start) {
                reg_free[ra->loc[active[j].temp]] = true;
                active[j] = active[--nactive];
            } else {
                j++;
            }
        }

        int r = -1;
        for (int q = 0; q < nregs; q++)
            if (reg_free[q]) { r = q; break; }

        if (r >= 0) {
            reg_free[r] = false;
            ra->loc[cur.temp] = r;
            active[nactive++] = cur;
            continue;
        }

        /* No register free: spill whichever interval ends last. */
        int victim = 0;
        for (int j = 1; j < nactive; j++)
            if (active[j].end > active[victim].end) victim = j;
        if (active[victim].end > cur.end) {
            int vt = active[victim].temp;
            ra->loc[cur.temp] = ra->loc[vt];
            ra->loc[vt] = -1 - ra->nslots++;
            active[victim] = cur;
        } else {
            ra->loc[cur.temp] = -1 - ra->nslots++;
        }
        ra->spills++;
    }

    for (int t = 0; t < nt; t++)
        if (ra->loc[t] >= 0 && ra->loc[t] + 1 > ra->regs_used) ra->regs_used = ra->loc[t] + 1;

    free(active);
    free(reg_free);
    free(iv);
    free(calls);
    free(start);
    free(end);
    return ra;
#undef EXTEND
}

void regalloc_free(RegAlloc *ra)
{
    if (!ra) return;
    free(ra->loc);
    free(ra);
}
