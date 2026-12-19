#include "files.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "common.h"

static char *join_path(const char *dir, const char *name)
{
    size_t dlen = strlen(dir);
    size_t nlen = strlen(name);
    int need_slash = dlen > 0 && dir[dlen - 1] != '/';
    char *path = malloc(dlen + (size_t)need_slash + nlen + 1);
    if (path == NULL) {
        return NULL;
    }
    memcpy(path, dir, dlen);
    if (need_slash) {
        path[dlen] = '/';
    }
    memcpy(path + dlen + (size_t)need_slash, name, nlen + 1);
    return path;
}

static int push_file(file_list *list, char *path, off_t size)
{
    if (list->count == list->cap) {
        size_t cap = list->cap == 0 ? 16 : list->cap * 2;
        log_file *items = realloc(list->items, cap * sizeof(*items));
        if (items == NULL) {
            return -1;
        }
        list->items = items;
        list->cap = cap;
    }
    list->items[list->count].path = path;
    list->items[list->count].size = size;
    list->count++;
    return 0;
}

static int probe_file(const char *path, off_t *size)
{
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (errno == ENOENT) {
            return 0;
        }
        fprintf(stderr, "%s: %s: %s\n", g_prog, path, strerror(errno));
        return -1;
    }

    int rc = 0;
    struct stat st = {0};
    if (fstat(fd, &st) != 0) {
        fprintf(stderr, "%s: %s: fstat: %s\n", g_prog, path, strerror(errno));
        rc = -1;
    } else if (S_ISREG(st.st_mode)) {
        *size = st.st_size;
        rc = 1;
    }

    if (close(fd) != 0) {
        fprintf(stderr, "%s: %s: close: %s\n", g_prog, path, strerror(errno));
        rc = -1;
    }
    return rc;
}

static int cmp_files(const void *a, const void *b)
{
    const log_file *fa = a;
    const log_file *fb = b;
    return strcmp(fa->path, fb->path);
}

static int scan_dir(const char *dir, DIR *d, file_list *out)
{
    for (;;) {
        errno = 0;
        struct dirent *de = readdir(d);
        if (de == NULL) {
            if (errno != 0) {
                fprintf(stderr, "%s: %s: readdir: %s\n", g_prog, dir, strerror(errno));
                return -1;
            }
            return 0;
        }
        if (de->d_name[0] == '.') {
            continue;
        }

        char *path = join_path(dir, de->d_name);
        if (path == NULL) {
            fprintf(stderr, "%s: out of memory\n", g_prog);
            return -1;
        }

        off_t size = 0;
        int probe = probe_file(path, &size);
        if (probe <= 0) {
            if (probe < 0) {
                out->failed++;
            }
            FREE_AND_NULL(path);
            continue;
        }
        if (push_file(out, path, size) != 0) {
            fprintf(stderr, "%s: out of memory\n", g_prog);
            FREE_AND_NULL(path);
            return -1;
        }
    }
}

int files_collect(const char *dir, file_list *out)
{
    out->items = NULL;
    out->count = 0;
    out->cap = 0;
    out->failed = 0;

    DIR *d = opendir(dir);
    if (d == NULL) {
        fprintf(stderr, "%s: %s: %s\n", g_prog, dir, strerror(errno));
        return -1;
    }

    int rc = scan_dir(dir, d, out);

    if (closedir(d) != 0) {
        fprintf(stderr, "%s: %s: closedir: %s\n", g_prog, dir, strerror(errno));
        rc = -1;
    }
    if (rc != 0) {
        files_free(out);
        return -1;
    }
    if (out->count > 1) {
        qsort(out->items, out->count, sizeof(*out->items), cmp_files);
    }
    return 0;
}

void files_free(file_list *list)
{
    for (size_t i = 0; i < list->count; i++) {
        FREE_AND_NULL(list->items[i].path);
    }
    FREE_AND_NULL(list->items);
    list->count = 0;
    list->cap = 0;
}
