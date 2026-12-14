/*
 * diag.h - error and warning messages.
 *
 * Every message uses the format gcc uses, so editors can jump to it:
 *     file:line:column: error: message
 */
#ifndef JSONC_DIAG_H
#define JSONC_DIAG_H

#include "common.h"

extern const char *diag_filename; /* the file being compiled         */
extern int diag_errors;           /* errors reported so far          */
extern int diag_warnings;         /* warnings reported so far        */

void diag_error(SrcPos pos, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
void diag_warning(SrcPos pos, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
void diag_note(SrcPos pos, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

#endif
