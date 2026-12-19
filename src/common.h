#ifndef LOGSTAT_COMMON_H
#define LOGSTAT_COMMON_H

#include <stdlib.h>

#define FREE_AND_NULL(p) \
    do { \
        free(p); \
        (p) = NULL; \
    } while (0)

#define TOP_N 10

extern const char *g_prog;

#endif
