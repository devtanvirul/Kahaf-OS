#ifndef KAHAF_ENROLL_H
#define KAHAF_ENROLL_H
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <time.h>

/* Private to an explicitly started listener and its forked children. */
typedef struct {
    unsigned char code[32];
    time_t deadline;
    int recovery;
    _Atomic int remaining;
} Enrollment;

enum { CLAIMED=0, COMPLETE=-1, ABORTED=-2 };
int enrollment_open(Enrollment *gate,const char *mode);
int enrollment_submit(Enrollment *gate,const char *code,char *password,size_t len);
int enrollment_status(Enrollment *gate);
#endif
