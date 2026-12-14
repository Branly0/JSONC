/*
 * vm.h - the JSONC Machine: loads JSM assembly and runs it (docs/JSM.md).
 */
#ifndef JSONC_VM_H
#define JSONC_VM_H

#include "common.h"

/* A run-time parameter given with -D name=value. */
typedef struct {
    const char *name;
    const char *value;
} VmParam;

/* Run an assembly program. On success the JSON document (pretty-printed,
   ending in a newline) is appended to out and 0 is returned. Errors are
   printed to stderr: 2 = the assembly cannot be loaded, 3 = run-time error. */
int vm_run(const char *text, const char *origin, const VmParam *params, int nparams,
           StrBuf *out);

#endif
