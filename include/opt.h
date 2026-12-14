/*
 * opt.h - optimisations on three-address code (course module 7).
 *
 * Together with constant folding on the IR tree (ir_fold), these are the
 * compiler's meaning-preserving optimisations:
 *   - local value numbering inside each basic block, which does
 *       common-subexpression elimination  (t5 = t1*t2 again -> t5 = t3)
 *       copy propagation                  (use t1 instead of its copy t4)
 *       constant folding on TAC           (both operands known)
 *       branch folding                    (iffalse true -> removed);
 *   - unreachable-code elimination and jump simplification on the CFG;
 *   - dead-code elimination using liveness (values nobody reads).
 * They run in a loop until nothing changes any more.
 */
#ifndef JSONC_OPT_H
#define JSONC_OPT_H

#include "tac.h"

typedef struct {
    int folds;        /* instructions turned into constants       */
    int cse;          /* recomputations replaced by a copy        */
    int copies;       /* operands replaced by an earlier temporary */
    int branches;     /* conditional jumps decided at compile time */
    int unreachable;  /* instructions removed as unreachable       */
    int jumps;        /* jumps and labels removed                  */
    int dead;         /* instructions removed as dead              */
} OptStats;

void opt_program(TacProgram *p, OptStats *stats);

#endif
