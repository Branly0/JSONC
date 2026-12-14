/*
 * diag.c - error and warning messages (see diag.h).
 */
#include "diag.h"

#include <stdarg.h>

const char *diag_filename = "<input>";
int diag_errors = 0;
int diag_warnings = 0;

/* After this many errors the rest would mostly be follow-up noise. */
#define MAX_REPORTED_ERRORS 20

static void report(SrcPos pos, const char *kind, const char *fmt, va_list ap)
{
    fprintf(stderr, "%s:%d:%d: %s: ", diag_filename, pos.line, pos.col, kind);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}

void diag_error(SrcPos pos, const char *fmt, ...)
{
    diag_errors++;
    if (diag_errors > MAX_REPORTED_ERRORS) {
        if (diag_errors == MAX_REPORTED_ERRORS + 1)
            fprintf(stderr, "%s: too many errors, stopping the report here\n",
                    diag_filename);
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    report(pos, "error", fmt, ap);
    va_end(ap);
}

void diag_warning(SrcPos pos, const char *fmt, ...)
{
    diag_warnings++;
    va_list ap;
    va_start(ap, fmt);
    report(pos, "warning", fmt, ap);
    va_end(ap);
}

void diag_note(SrcPos pos, const char *fmt, ...)
{
    if (diag_errors > MAX_REPORTED_ERRORS) return;
    va_list ap;
    va_start(ap, fmt);
    report(pos, "note", fmt, ap);
    va_end(ap);
}
