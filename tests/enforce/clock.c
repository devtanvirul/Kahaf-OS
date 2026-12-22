/* Test link only (--wrap=split_clock). The first line of a file holds the
 * offset of the wall clock in seconds and whether a time service set it. */
#define _GNU_SOURCE
#include "../../traffic/split.h"
#include <stdio.h>
#include <time.h>

bool __wrap_split_clock(void *unused,int64_t *wall,int64_t *boot,bool *synced);
bool __wrap_split_clock(void *unused,int64_t *wall,int64_t *boot,bool *synced)
{
    (void)unused;
    long long offset;
    int set;
    struct timespec up;
    FILE *file=fopen(CLOCK_FILE,"r");
    if (!file) return false;
    bool ok=fscanf(file,"%lld %d",&offset,&set)==2 && !clock_gettime(CLOCK_BOOTTIME,&up);
    fclose(file);
    if (!ok) return false;
    *wall=time(NULL)+offset;
    *boot=up.tv_sec;
    *synced=set;
    return true;
}
