#include "strmap.h"

#include <stdlib.h>
#include <string.h>

#include "common.h"

#define STRMAP_INIT_CAP 1024

static uint64_t hash_bytes(const char *s, size_t len)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (unsigned char)s[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static strmap_entry *find_slot(
    strmap_entry *slots,
    size_t cap,
    const char *key,
    size_t len,
    uint64_t hash
)
{
    size_t mask = cap - 1;
    size_t i = (size_t)hash & mask;
    while (slots[i].key != NULL) {
        strmap_entry *e = &slots[i];
        if (e->hash == hash && e->len == len && memcmp(e->key, key, len) == 0) {
            return e;
        }
        i = (i + 1) & mask;
    }
    return &slots[i];
}

static int alloc_slots(strmap *m, size_t cap)
{
    strmap_entry *slots = calloc(cap, sizeof(*slots));
    if (slots == NULL) {
        return -1;
    }
    m->slots = slots;
    m->cap = cap;
    m->count = 0;
    return 0;
}

static int grow(strmap *m)
{
    strmap_entry *old = m->slots;
    size_t old_cap = m->cap;
    if (old_cap > SIZE_MAX / 2 / sizeof(*old)) {
        return -1;
    }
    if (alloc_slots(m, old_cap * 2) != 0) {
        return -1;
    }
    size_t count = 0;
    for (size_t i = 0; i < old_cap; i++) {
        if (old[i].key != NULL) {
            *find_slot(m->slots, m->cap, old[i].key, old[i].len, old[i].hash) = old[i];
            count++;
        }
    }
    m->count = count;
    FREE_AND_NULL(old);
    return 0;
}

static int reserve_one(strmap *m)
{
    if ((m->count + 1) * 10 > m->cap * 7) {
        return grow(m);
    }
    return 0;
}

int strmap_init(strmap *m)
{
    m->slots = NULL;
    m->cap = 0;
    m->count = 0;
    return alloc_slots(m, STRMAP_INIT_CAP);
}

void strmap_free(strmap *m)
{
    if (m->slots != NULL) {
        for (size_t i = 0; i < m->cap; i++) {
            FREE_AND_NULL(m->slots[i].key);
        }
    }
    FREE_AND_NULL(m->slots);
    m->cap = 0;
    m->count = 0;
}

int strmap_add(strmap *m, const char *key, size_t len, uint64_t delta)
{
    uint64_t hash = hash_bytes(key, len);
    strmap_entry *e = find_slot(m->slots, m->cap, key, len, hash);
    if (e->key != NULL) {
        e->value += delta;
        return 0;
    }

    if (reserve_one(m) != 0) {
        return -1;
    }
    e = find_slot(m->slots, m->cap, key, len, hash);

    char *copy = malloc(len + 1);
    if (copy == NULL) {
        return -1;
    }
    memcpy(copy, key, len);
    copy[len] = '\0';

    e->key = copy;
    e->len = len;
    e->hash = hash;
    e->value = delta;
    m->count++;
    return 0;
}

int strmap_merge(strmap *dst, strmap *src)
{
    for (size_t i = 0; i < src->cap; i++) {
        strmap_entry *s = &src->slots[i];
        if (s->key == NULL) {
            continue;
        }

        strmap_entry *d = find_slot(dst->slots, dst->cap, s->key, s->len, s->hash);
        if (d->key != NULL) {
            d->value += s->value;
            FREE_AND_NULL(s->key);
            src->count--;
            continue;
        }

        if (reserve_one(dst) != 0) {
            return -1;
        }
        d = find_slot(dst->slots, dst->cap, s->key, s->len, s->hash);
        *d = *s;
        dst->count++;
        s->key = NULL;
        src->count--;
    }
    return 0;
}

static int item_before(const strmap_item *a, const strmap_item *b)
{
    if (a->value != b->value) {
        return a->value > b->value;
    }
    return strcmp(a->key, b->key) < 0;
}

size_t strmap_top(const strmap *m, strmap_item *out, size_t k)
{
    size_t n = 0;
    for (size_t i = 0; i < m->cap && k > 0; i++) {
        const strmap_entry *e = &m->slots[i];
        if (e->key == NULL) {
            continue;
        }

        strmap_item it = {.key = e->key, .value = e->value};
        if (n == k && !item_before(&it, &out[n - 1])) {
            continue;
        }

        size_t pos = n < k ? n : k - 1;
        while (pos > 0 && item_before(&it, &out[pos - 1])) {
            out[pos] = out[pos - 1];
            pos--;
        }
        out[pos] = it;
        if (n < k) {
            n++;
        }
    }
    return n;
}
