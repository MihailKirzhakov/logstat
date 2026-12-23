#include "logparse.h"

#include <stdbool.h>

typedef struct {
    const char *p;
    const char *end;
} cursor;

static bool at_end(const cursor *c)
{
    return c->p >= c->end;
}

static unsigned char peek(const cursor *c)
{
    return (unsigned char)*c->p;
}

static bool is_space(unsigned char ch)
{
    return ch == ' ' || ch == '\t';
}

static bool is_digit(unsigned char ch)
{
    return ch >= '0' && ch <= '9';
}

static int skip_spaces(cursor *c)
{
    if (at_end(c) || !is_space(peek(c))) {
        return -1;
    }
    while (!at_end(c) && is_space(peek(c))) {
        c->p++;
    }
    return 0;
}

static int skip_token(cursor *c)
{
    const char *start = c->p;
    while (!at_end(c) && !is_space(peek(c))) {
        c->p++;
    }
    return c->p > start ? 0 : -1;
}

static int skip_bracketed(cursor *c)
{
    if (at_end(c) || peek(c) != '[') {
        return -1;
    }
    while (!at_end(c) && peek(c) != ']') {
        c->p++;
    }
    if (at_end(c)) {
        return -1;
    }
    c->p++;
    return 0;
}

static int read_quoted(cursor *c, const char **out, size_t *out_len)
{
    if (at_end(c) || peek(c) != '"') {
        return -1;
    }
    c->p++;
    const char *start = c->p;
    while (!at_end(c) && peek(c) != '"') {
        if (peek(c) == '\\' && c->p + 1 < c->end) {
            c->p++;
        }
        c->p++;
    }
    if (at_end(c)) {
        return -1;
    }
    *out = start;
    *out_len = (size_t)(c->p - start);
    c->p++;
    return 0;
}

static int read_status(cursor *c)
{
    const char *start = c->p;
    while (!at_end(c) && is_digit(peek(c))) {
        c->p++;
    }
    return c->p > start ? 0 : -1;
}

static int read_bytes(cursor *c, uint64_t *bytes)
{
    if (!at_end(c) && peek(c) == '-') {
        c->p++;
        *bytes = 0;
        return 0;
    }

    const char *start = c->p;
    uint64_t v = 0;
    while (!at_end(c) && is_digit(peek(c))) {
        unsigned d = (unsigned)(peek(c) - '0');
        if (v > (UINT64_MAX - d) / 10) {
            return -1;
        }
        v = v * 10 + d;
        c->p++;
    }
    if (c->p == start) {
        return -1;
    }
    *bytes = v;
    return 0;
}

static void request_url(const char *req, size_t len, const char **url, size_t *url_len)
{
    const char *end = req + len;
    const char *p = req;
    while (p < end && !is_space((unsigned char)*p)) {
        p++;
    }
    while (p < end && is_space((unsigned char)*p)) {
        p++;
    }
    if (p == end) {
        *url = req;
        *url_len = len;
        return;
    }
    const char *start = p;
    while (p < end && !is_space((unsigned char)*p)) {
        p++;
    }
    *url = start;
    *url_len = (size_t)(p - start);
}

int log_parse_line(const char *line, size_t len, log_record *rec)
{
    cursor c = {.p = line, .end = line + len};
    const char *req = NULL;
    size_t req_len = 0;
    const char *ref = NULL;
    size_t ref_len = 0;
    uint64_t bytes = 0;

    for (int i = 0; i < 3; i++) {
        if (skip_token(&c) != 0 || skip_spaces(&c) != 0) {
            return -1;
        }
    }
    if (
        skip_bracketed(&c) != 0
        || skip_spaces(&c) != 0
        || read_quoted(&c, &req, &req_len) != 0
        || skip_spaces(&c) != 0
        || read_status(&c) != 0
        || skip_spaces(&c) != 0
        || read_bytes(&c, &bytes) != 0
        || skip_spaces(&c) != 0
        || read_quoted(&c, &ref, &ref_len) != 0
    ) {
        return -1;
    }

    request_url(req, req_len, &rec->url, &rec->url_len);
    if (rec->url_len == 0) {
        rec->url = "-";
        rec->url_len = 1;
    }
    if (ref_len == 0 || (ref_len == 1 && ref[0] == '-')) {
        rec->referer = NULL;
        rec->referer_len = 0;
    } else {
        rec->referer = ref;
        rec->referer_len = ref_len;
    }
    rec->bytes = bytes;
    return 0;
}
