#ifndef KAHAF_SOURCE_H
#define KAHAF_SOURCE_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

/* The caller owns a private working directory and serializes updates. */
typedef struct {
    FILE *file;
    struct stat before;
    char name[48];
} LeaseSource;

FILE *source_open(LeaseSource *src,uint64_t generation);
bool source_finish(LeaseSource *src);
bool source_process(uint32_t pid,uint64_t started);
#endif
