/*
 * regalloc.h - register allocation by linear scan (course module 7).
 *
 * The target machine has K registers (option -r, default 4). Two of them,
 * r(K-2) and r(K-1), are kept as scratch registers for loading spilled
 * values, so K-2 registers are handed out to temporaries.
 *
 * Each temporary is live from its definition to its last use: its live
 * interval. Intervals are visited in order of their start; a temporary gets
 * a free register if there is one, otherwise the interval that ends last is
 * spilled to a slot in the procedure's stack frame (its activation record).
 *
 * Calling convention: every register is caller-saved, because the called
 * procedure may use all of them. So a temporary that is live across a CALL
 * always lives in a frame slot.
 */
#ifndef JSONC_REGALLOC_H
#define JSONC_REGALLOC_H

#include "tac.h"

typedef struct {
    int *loc;      /* per temporary: register number (>= 0), or -1 - slot */
    int nslots;    /* frame slots needed                                  */
    int spills;    /* temporaries placed in the frame                     */
    int regs_used; /* highest register used + 1                           */
} RegAlloc;

RegAlloc *regalloc_proc(const TacProc *p, int k);
void regalloc_free(RegAlloc *ra);

#endif
