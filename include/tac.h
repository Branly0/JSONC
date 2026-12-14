/*
 * tac.h - the typed IR, part 2: three-address code (course module 6).
 *
 * Each instruction does at most one operation on at most two operands and
 * writes one temporary:   t3 = t1 + t2.   Temporaries are unlimited here;
 * the register allocator later maps them onto the machine's few registers.
 *
 * Every object and array becomes its own procedure that writes that object
 * to the output; a nested object is a CALL. Procedure 0 is "main".
 */
#ifndef JSONC_TAC_H
#define JSONC_TAC_H

#include "ir.h"

typedef enum {
    TAC_CONST,  /* dst = constant                         */
    TAC_PARAM,  /* dst = parameter str                    */
    TAC_COPY,   /* dst = a                                */
    TAC_UNARY,  /* dst = op a                             */
    TAC_BINARY, /* dst = a op b                           */
    TAC_LABEL,  /* target:                                */
    TAC_JUMP,   /* goto target                            */
    TAC_JUMPF,  /* if a is false goto target              */
    TAC_JUMPT,  /* if a is true goto target               */
    TAC_OBEGIN, /* output: start an object                */
    TAC_OEND,   /* output: end the object                 */
    TAC_ABEGIN, /* output: start an array                 */
    TAC_AEND,   /* output: end the array                  */
    TAC_KEY,    /* output: the key str of the next member */
    TAC_EMIT,   /* output: the value in a                 */
    TAC_CALL,   /* run procedure target (writes a value)  */
    TAC_NOP     /* deleted by an optimisation             */
} TacKind;

typedef struct {
    TacKind kind;
    Op op;
    int dst, a, b;   /* temporaries, -1 when unused                  */
    Type ctype;      /* TAC_CONST: type of the constant              */
    double num;      /* TAC_CONST number                             */
    bool bval;       /* TAC_CONST boolean                            */
    char *str;       /* TAC_CONST string, PARAM name, KEY (owned)    */
    int target;      /* label id, or procedure index for TAC_CALL    */
    int su;          /* TAC_EMIT: Sethi-Ullman label of the value    */
} Tac;

typedef struct {
    char *name;      /* "main", "p1", ...                            */
    char *comment;   /* e.g. "object at 3:5"                         */
    Tac *code;
    int n, cap;
    int ntemps;      /* temporaries t0 .. t(ntemps-1)                */
    int nlabels;
} TacProc;

typedef struct {
    TacProc *procs;
    int n, cap;
} TacProgram;

/* Lower the IR to TAC. With sethi_ullman, the operand that needs more
   registers is evaluated first; without it, always left to right. */
TacProgram *tac_generate(IrModule *m, bool sethi_ullman);
void tac_print(FILE *out, const TacProgram *p);
void tac_print_instr(FILE *out, const Tac *t);
void tac_free(TacProgram *p);

/* Temporaries read by t (returns how many, at most 2) and the one written. */
int tac_uses(const Tac *t, int uses[2]);
int tac_def(const Tac *t);

/* True for instructions that only compute a value: they can be deleted when
   the value is unused. PARAM and num() can fail at run time, so they stay. */
bool tac_is_pure(const Tac *t);

/* Remove TAC_NOP instructions. */
void tac_compact(TacProc *p);

#endif
