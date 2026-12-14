/*
 * sema.h - semantic analysis (course module 5).
 *
 * The parser only checks the shape of the input. This pass checks its
 * meaning, with these rules (decision 1 in CONTEXT.md):
 *   - keys inside one object are unique (a symbol table per object);
 *   - every @reference points to an existing string, number, boolean or
 *     null value, and references never form a cycle;
 *   - every operator gets operands of the right types (type checking);
 *   - number literals are finite;
 *   - after following references, an expression stays below
 *     JSONC_MAX_DEPTH levels and JSONC_MAX_EXPANDED operations.
 * Every AST node receives its static type in node->type.
 */
#ifndef JSONC_SEMA_H
#define JSONC_SEMA_H

#include "ast.h"

/* Returns true if the document has no semantic errors. */
bool sema_check(AstNode *document);

#endif
