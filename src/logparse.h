#ifndef LOGSTAT_LOGPARSE_H
#define LOGSTAT_LOGPARSE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *url;
    size_t url_len;
    const char *referer;
    size_t referer_len;
    uint64_t bytes;
} log_record;

int log_parse_line(const char *line, size_t len, log_record *rec);

#endif
