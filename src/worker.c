#include "worker.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "logparse.h"

#define CHUNK_SIZE ((off_t)4 * 1024 * 1024)

typedef struct {
    const char *path;
    off_t start;
    off_t end;
} task;

typedef struct {
    task *tasks;
    size_t ntasks;
    atomic_size_t next;
    atomic_bool abort;
} shared_ctx;

typedef struct {
    shared_ctx *shared;
    log_stats stats;
    int status;
} worker_ctx;

int stats_init(log_stats *s)
{
    s->bytes = 0;
    s->lines = 0;
    s->malformed = 0;
    s->failed_chunks = 0;
    if (strmap_init(&s->urls) != 0) {
        return -1;
    }
    if (strmap_init(&s->referers) != 0) {
        strmap_free(&s->urls);
        return -1;
    }
    return 0;
}

void stats_free(log_stats *s)
{
    strmap_free(&s->urls);
    strmap_free(&s->referers);
}

static int stats_merge(log_stats *dst, log_stats *src)
{
    dst->bytes += src->bytes;
    dst->lines += src->lines;
    dst->malformed += src->malformed;
    dst->failed_chunks += src->failed_chunks;
    if (strmap_merge(&dst->urls, &src->urls) != 0) {
        return -1;
    }
    return strmap_merge(&dst->referers, &src->referers);
}

static int account_line(log_stats *s, char *line, size_t len)
{
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        len--;
    }
    if (len == 0) {
        return 0;
    }

    s->lines++;
    log_record rec = {0};
    if (log_parse_line(line, len, &rec) != 0) {
        s->malformed++;
        return 0;
    }

    s->bytes += rec.bytes;
    if (strmap_add(&s->urls, rec.url, rec.url_len, rec.bytes) != 0) {
        return -1;
    }
    if (rec.referer != NULL) {
        if (strmap_add(&s->referers, rec.referer, rec.referer_len, 1) != 0) {
            return -1;
        }
    }
    return 0;
}

static int run_task(const task *t, log_stats *s, char **buf, size_t *cap)
{
    FILE *f = fopen(t->path, "r");
    if (f == NULL) {
        fprintf(stderr, "%s: %s: %s\n", g_prog, t->path, strerror(errno));
        return 1;
    }

    int rc = 0;
    off_t pos = t->start;
    if (t->start > 0) {
        if (fseeko(f, t->start - 1, SEEK_SET) != 0) {
            fprintf(stderr, "%s: %s: fseeko: %s\n", g_prog, t->path, strerror(errno));
            rc = 1;
        } else {
            ssize_t n = getline(buf, cap, f);
            pos = n > 0 ? t->start - 1 + n : t->end;
        }
    }

    while (rc == 0 && pos < t->end) {
        errno = 0;
        ssize_t n = getline(buf, cap, f);
        if (n < 0) {
            if (errno == ENOMEM) {
                rc = -1;
            }
            break;
        }
        pos += n;
        if (account_line(s, *buf, (size_t)n) != 0) {
            rc = -1;
        }
    }

    if (rc == 0 && ferror(f)) {
        fprintf(stderr, "%s: %s: read: %s\n", g_prog, t->path, strerror(errno));
        rc = 1;
    }
    if (fclose(f) != 0 && rc == 0) {
        fprintf(stderr, "%s: %s: close: %s\n", g_prog, t->path, strerror(errno));
        rc = 1;
    }
    if (rc < 0) {
        fprintf(stderr, "%s: out of memory\n", g_prog);
    }
    return rc;
}

static void *worker_main(void *arg)
{
    worker_ctx *w = arg;
    shared_ctx *sh = w->shared;
    char *buf = NULL;
    size_t cap = 0;

    while (!atomic_load(&sh->abort)) {
        size_t i = atomic_fetch_add(&sh->next, 1);
        if (i >= sh->ntasks) {
            break;
        }
        int rc = run_task(&sh->tasks[i], &w->stats, &buf, &cap);
        if (rc > 0) {
            w->stats.failed_chunks++;
        } else if (rc < 0) {
            w->status = -1;
            atomic_store(&sh->abort, true);
        }
    }

    FREE_AND_NULL(buf);
    return NULL;
}

static int build_tasks(const file_list *files, task **out, size_t *count)
{
    size_t n = 0;
    for (size_t i = 0; i < files->count; i++) {
        n += (size_t)((files->items[i].size + CHUNK_SIZE - 1) / CHUNK_SIZE);
    }
    *out = NULL;
    *count = 0;
    if (n == 0) {
        return 0;
    }

    task *tasks = calloc(n, sizeof(*tasks));
    if (tasks == NULL) {
        return -1;
    }
    size_t k = 0;
    for (size_t i = 0; i < files->count; i++) {
        const log_file *f = &files->items[i];
        for (off_t start = 0; start < f->size; start += CHUNK_SIZE) {
            off_t end = f->size - start > CHUNK_SIZE ? start + CHUNK_SIZE : f->size;
            tasks[k].path = f->path;
            tasks[k].start = start;
            tasks[k].end = end;
            k++;
        }
    }
    *out = tasks;
    *count = k;
    return 0;
}

static int run_workers(shared_ctx *sh, worker_ctx *workers, unsigned nthreads)
{
    pthread_t *tids = calloc(nthreads, sizeof(*tids));
    if (tids == NULL) {
        fprintf(stderr, "%s: out of memory\n", g_prog);
        return -1;
    }

    int rc = 0;
    unsigned started = 0;
    for (; started < nthreads; started++) {
        int err = pthread_create(&tids[started], NULL, worker_main, &workers[started]);
        if (err != 0) {
            fprintf(stderr, "%s: pthread_create: %s\n", g_prog, strerror(err));
            atomic_store(&sh->abort, true);
            rc = -1;
            break;
        }
    }
    for (unsigned i = 0; i < started; i++) {
        int err = pthread_join(tids[i], NULL);
        if (err != 0) {
            fprintf(stderr, "%s: pthread_join: %s\n", g_prog, strerror(err));
            rc = -1;
        }
    }

    FREE_AND_NULL(tids);
    return rc;
}

int process_files(const file_list *files, unsigned nthreads, log_stats *total)
{
    shared_ctx sh = {.tasks = NULL, .ntasks = 0};
    atomic_init(&sh.next, 0);
    atomic_init(&sh.abort, false);
    if (build_tasks(files, &sh.tasks, &sh.ntasks) != 0) {
        fprintf(stderr, "%s: out of memory\n", g_prog);
        return -1;
    }
    if (sh.ntasks == 0) {
        FREE_AND_NULL(sh.tasks);
        return 0;
    }
    if (nthreads > sh.ntasks) {
        nthreads = (unsigned)sh.ntasks;
    }

    worker_ctx *workers = calloc(nthreads, sizeof(*workers));
    if (workers == NULL) {
        fprintf(stderr, "%s: out of memory\n", g_prog);
        FREE_AND_NULL(sh.tasks);
        return -1;
    }

    int rc = 0;
    unsigned ready = 0;
    for (; ready < nthreads; ready++) {
        workers[ready].shared = &sh;
        workers[ready].status = 0;
        if (stats_init(&workers[ready].stats) != 0) {
            fprintf(stderr, "%s: out of memory\n", g_prog);
            rc = -1;
            break;
        }
    }

    if (rc == 0) {
        rc = run_workers(&sh, workers, nthreads);
    }

    for (unsigned i = 0; i < ready; i++) {
        if (workers[i].status != 0) {
            rc = -1;
        }
        if (rc == 0 && stats_merge(total, &workers[i].stats) != 0) {
            fprintf(stderr, "%s: out of memory\n", g_prog);
            rc = -1;
        }
        stats_free(&workers[i].stats);
    }

    FREE_AND_NULL(workers);
    FREE_AND_NULL(sh.tasks);
    return rc;
}
