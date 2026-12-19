#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "files.h"
#include "strmap.h"
#include "worker.h"

#define MAX_THREADS 1024

const char *g_prog = "logstat";

static void usage(void)
{
    fprintf(stderr, "usage: %s LOG_DIR THREADS\n", g_prog);
    fprintf(stderr, "  THREADS: number of worker threads, 1..%d\n", MAX_THREADS);
}

static int parse_threads(const char *s, unsigned *out)
{
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < 1 || v > MAX_THREADS) {
        return -1;
    }
    *out = (unsigned)v;
    return 0;
}

static void print_top(const char *title, const strmap *m, const char *unit)
{
    strmap_item top[TOP_N] = {{0}};
    size_t n = strmap_top(m, top, TOP_N);

    printf("\n%s:\n", title);
    if (n == 0) {
        printf("  (none)\n");
        return;
    }
    for (size_t i = 0; i < n; i++) {
        printf("%3zu. %15" PRIu64 " %s  %s\n", i + 1, top[i].value, unit, top[i].key);
    }
}

static int print_report(const file_list *files, const log_stats *s)
{
    printf("Files processed:   %zu\n", files->count);
    printf("Lines:             %" PRIu64 "\n", s->lines);
    printf("Malformed lines:   %" PRIu64 "\n", s->malformed);
    printf("Total bytes sent:  %" PRIu64 "\n", s->bytes);
    print_top("Top 10 URLs by traffic", &s->urls, "bytes");
    print_top("Top 10 referers", &s->referers, "hits ");

    if (fflush(stdout) != 0) {
        fprintf(stderr, "%s: stdout: %s\n", g_prog, strerror(errno));
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 0 && argv[0] != NULL && argv[0][0] != '\0') {
        g_prog = argv[0];
    }
    if (argc != 3) {
        usage();
        return 2;
    }

    unsigned nthreads = 0;
    if (parse_threads(argv[2], &nthreads) != 0) {
        fprintf(stderr, "%s: invalid thread count '%s'\n", g_prog, argv[2]);
        usage();
        return 2;
    }

    file_list files = {0};
    if (files_collect(argv[1], &files) != 0) {
        return EXIT_FAILURE;
    }
    if (files.count == 0) {
        fprintf(stderr, "%s: %s: no readable log files\n", g_prog, argv[1]);
    }

    log_stats total = {0};
    if (stats_init(&total) != 0) {
        fprintf(stderr, "%s: out of memory\n", g_prog);
        files_free(&files);
        return EXIT_FAILURE;
    }

    int rc = EXIT_SUCCESS;
    if (process_files(&files, nthreads, &total) != 0) {
        rc = EXIT_FAILURE;
    } else {
        if (files.failed > 0 || total.failed_chunks > 0) {
            fprintf(stderr, "%s: some files could not be read, statistics are partial\n", g_prog);
            rc = EXIT_FAILURE;
        }
        if (print_report(&files, &total) != 0) {
            rc = EXIT_FAILURE;
        }
    }

    stats_free(&total);
    files_free(&files);
    return rc;
}
