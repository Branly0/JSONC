/*
 * symtab.c - open-addressing hash table (see symtab.h).
 *
 * Lookups and inserts take constant time on average, so checking an object
 * with n keys for duplicates costs O(n) instead of O(n^2).
 */
#include "symtab.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *key; /* NULL = empty slot */
    long value;
} Slot;

struct Symtab {
    Slot *slots;
    size_t cap;   /* always a power of two */
    size_t count;
};

/* FNV-1a: a simple, well-spread string hash. */
static uint64_t hash(const char *s)
{
    uint64_t h = 1469598103934665603ULL;
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 1099511628211ULL;
    }
    return h;
}

Symtab *symtab_new(void)
{
    Symtab *t = xcalloc(1, sizeof *t);
    t->cap = 16;
    t->slots = xcalloc(t->cap, sizeof *t->slots);
    return t;
}

void symtab_free(Symtab *t)
{
    if (!t) return;
    free(t->slots);
    free(t);
}

/* Linear probing: the slot holding key, or the empty slot where it goes. */
static Slot *find(const Symtab *t, const char *key)
{
    size_t i = (size_t)hash(key) & (t->cap - 1);
    while (t->slots[i].key && strcmp(t->slots[i].key, key) != 0)
        i = (i + 1) & (t->cap - 1);
    return &t->slots[i];
}

static void grow(Symtab *t)
{
    Slot *old = t->slots;
    size_t old_cap = t->cap;
    t->cap *= 2;
    t->slots = xcalloc(t->cap, sizeof *t->slots);
    for (size_t i = 0; i < old_cap; i++)
        if (old[i].key) *find(t, old[i].key) = old[i];
    free(old);
}

long symtab_lookup(const Symtab *t, const char *key)
{
    const Slot *s = find(t, key);
    return s->key ? s->value : -1;
}

bool symtab_insert(Symtab *t, const char *key, long value)
{
    if ((t->count + 1) * 4 > t->cap * 3) grow(t); /* keep load <= 75% */
    Slot *s = find(t, key);
    if (s->key) return false;
    s->key = key;
    s->value = value;
    t->count++;
    return true;
}

size_t symtab_count(const Symtab *t) { return t->count; }
