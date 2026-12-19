#ifndef LOGSTAT_WORKER_H
#define LOGSTAT_WORKER_H

#include <stdint.h>

#include "files.h"
#include "strmap.h"

typedef struct {
    strmap urls;
    strmap referers;
    uint64_t bytes;
    uint64_t lines;
    uint64_t malformed;
    uint64_t failed_chunks;
} log_stats;

int stats_init(log_stats *s);
void stats_free(log_stats *s);

int process_files(const file_list *files, unsigned nthreads, log_stats *total);

#endif
