/*
 * symtab.h - symbol table: a hash map from key text to a number.
 *
 * Semantic analysis gives every object its own table (one scope per object)
 * mapping each key to the index of its member. Inserting a key that is
 * already there fails, which is how duplicate keys are found, and @references
 * look keys up here. Keys are borrowed, not copied: they belong to the AST.
 */
#ifndef JSONC_SYMTAB_H
#define JSONC_SYMTAB_H

#include "common.h"

typedef struct Symtab Symtab;

Symtab *symtab_new(void);
void symtab_free(Symtab *t);

/* Returns the stored value, or -1 if key is not in the table. */
long symtab_lookup(const Symtab *t, const char *key);

/* Adds key -> value. Returns false (and changes nothing) if key exists. */
bool symtab_insert(Symtab *t, const char *key, long value);

size_t symtab_count(const Symtab *t);

#endif
