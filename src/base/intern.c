/* 문자열 인터닝: 같은 문자열은 같은 Sym */
#include "base/base.h"

#include <string.h>

static uint32_t hash_bytes(const char *s, size_t n) {
    uint32_t h = 2166136261u; /* FNV-1a */
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

void interner_init(Interner *in) {
    memset(in, 0, sizeof *in);
    arena_init(&in->arena);
    in->cap = 256;
    in->strs = bbn_malloc(in->cap * sizeof *in->strs);
    in->lens = bbn_malloc(in->cap * sizeof *in->lens);
    in->strs[0] = "";
    in->lens[0] = 0;
    in->count = 1;
    in->table_cap = 512;
    in->table = bbn_calloc(in->table_cap, sizeof *in->table);
}

void interner_free(Interner *in) {
    arena_free(&in->arena);
    free(in->strs);
    free(in->lens);
    free(in->table);
    memset(in, 0, sizeof *in);
}

static void rehash(Interner *in) {
    uint32_t cap = in->table_cap * 2;
    uint32_t *t = bbn_calloc(cap, sizeof *t);
    for (uint32_t s = 1; s < in->count; s++) {
        uint32_t i = hash_bytes(in->strs[s], in->lens[s]) & (cap - 1);
        while (t[i]) i = (i + 1) & (cap - 1);
        t[i] = s;
    }
    free(in->table);
    in->table = t;
    in->table_cap = cap;
}

Sym intern(Interner *in, const char *s, size_t n) {
    uint32_t mask = in->table_cap - 1;
    uint32_t i = hash_bytes(s, n) & mask;
    while (in->table[i]) {
        Sym cand = in->table[i];
        if (in->lens[cand] == n && memcmp(in->strs[cand], s, n) == 0) return cand;
        i = (i + 1) & mask;
    }
    if (in->count == in->cap) {
        in->cap *= 2;
        in->strs = bbn_realloc(in->strs, in->cap * sizeof *in->strs);
        in->lens = bbn_realloc(in->lens, in->cap * sizeof *in->lens);
    }
    Sym sym = in->count++;
    in->strs[sym] = arena_strndup(&in->arena, s, n);
    in->lens[sym] = (uint32_t)n;
    in->table[i] = sym;
    if (in->count * 2 > in->table_cap) rehash(in);
    return sym;
}

const char *sym_str(const Interner *in, Sym s) {
    return in->strs[s];
}

size_t sym_len(const Interner *in, Sym s) {
    return in->lens[s];
}
