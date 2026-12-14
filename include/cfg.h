/*
 * cfg.h - basic blocks, the control-flow graph, and liveness analysis.
 *
 * A basic block is a straight run of instructions: control enters only at
 * the first one (the "leader") and leaves only after the last one. The CFG
 * has one node per block and an edge wherever control can flow from one
 * block to another.
 *
 * Liveness: a temporary is live at a point if its current value may still be
 * read later. Computed backwards over the CFG:
 *     live_out(B) = union of live_in(S) for every successor S
 *     live_in(B)  = uses(B) + (live_out(B) - defs(B))
 * Only "global" temporaries (used in a block other than where they are
 * defined) need these sets; all others die inside their block.
 */
#ifndef JSONC_CFG_H
#define JSONC_CFG_H

#include <stdint.h>

#include "tac.h"

typedef struct {
    int first, last;  /* instruction indices, inclusive */
    int succ[2];
    int nsucc;
    bool reachable;
} BasicBlock;

typedef struct {
    BasicBlock *blocks;
    int n;
    int *block_of;    /* instruction index -> block index */
} Cfg;

Cfg *cfg_build(const TacProc *p);
void cfg_free(Cfg *c);

/* Print the blocks of every procedure (--cfg) or a Graphviz graph (--dot). */
void cfg_print(FILE *out, const TacProgram *p);
void cfg_dot(FILE *out, const TacProgram *p);

typedef struct {
    int nglobal;      /* number of global temporaries          */
    int *global_of;   /* temp -> global index, or -1           */
    int *temp_of;     /* global index -> temp                  */
    int words;        /* uint64_t words per set                */
    uint64_t *in;     /* n blocks * words                      */
    uint64_t *out;
} Liveness;

Liveness *liveness_compute(const TacProc *p, const Cfg *c);
void liveness_free(Liveness *l);

static inline bool live_get(const uint64_t *set, int g)
{
    return (set[g / 64] >> (g % 64)) & 1;
}

#endif
