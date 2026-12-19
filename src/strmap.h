#ifndef LOGSTAT_STRMAP_H
#define LOGSTAT_STRMAP_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    char *key;
    size_t len;
    uint64_t hash;
    uint64_t value;
} strmap_entry;

typedef struct {
    strmap_entry *slots;
    size_t cap;
    size_t count;
} strmap;

typedef struct {
    const char *key;
    uint64_t value;
} strmap_item;

int strmap_init(strmap *m);
void strmap_free(strmap *m);

int strmap_add(strmap *m, const char *key, size_t len, uint64_t delta);

int strmap_merge(strmap *dst, strmap *src);

size_t strmap_top(const strmap *m, strmap_item *out, size_t k);

#endif
