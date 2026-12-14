/*
 * codegen.h - code generation for the JSONC Machine (decision 3).
 *
 * The target is a small register machine, documented in docs/JSM.md:
 * K registers, procedures with stack frames, and output instructions that
 * write JSON. The generated text is "JSM assembly"; `jsonc --exec` runs it.
 */
#ifndef JSONC_CODEGEN_H
#define JSONC_CODEGEN_H

#include "tac.h"

typedef struct {
    int procs;
    int instructions;
    int spills;
    int slots;
    int max_regs;
    int reloads_removed; /* by the peephole optimisation */
} CodegenStats;

/* Append the assembly for p to out. k = number of machine registers (>= 3).
   peephole: remove a reload of a slot that was stored just before. */
void codegen_program(StrBuf *out, const TacProgram *p, int k, bool peephole,
                     const char *source, CodegenStats *stats);

#endif
