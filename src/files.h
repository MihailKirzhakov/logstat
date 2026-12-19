#ifndef LOGSTAT_FILES_H
#define LOGSTAT_FILES_H

#include <stddef.h>
#include <sys/types.h>

typedef struct {
    char *path;
    off_t size;
} log_file;

typedef struct {
    log_file *items;
    size_t count;
    size_t cap;
    size_t failed;
} file_list;

int files_collect(const char *dir, file_list *out);
void files_free(file_list *list);

#endif
