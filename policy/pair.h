#ifndef KAHAF_PAIR_H
#define KAHAF_PAIR_H
#include "history.h"

/* Caller supplies trusted private billing.db and usage.db in a private
 * directory, under one coordinator. No browser or live activation API. */
typedef struct { uint64_t required,available,largest; } PairSpace;
int pair_space(uint64_t billing,uint64_t usage,uint64_t block,uint64_t available,
               uint64_t file_limit,PairSpace *out);
int pair_preflight(const char *saved,const char *name,PairSpace *out);
int pair_snapshot(const char *name,sqlite3_int64 now,HistorySummary *out);
int pair_candidate(sqlite3 *reference,const char *name,const char *candidate,
                   sqlite3_int64 now,HistorySummary *out);

#include "../backend/impact.h"
typedef struct {
    LedgerImpact billing;
    HistorySummary current,saved;
    ImpactRows accounts,devices;
    int as_of_day;
} PairImpact;
typedef struct PairReview PairReview;
int pair_review(const char *name,sqlite3_int64 now,PairReview **review,PairImpact *out);
int pair_recheck(PairReview *review,sqlite3_int64 now);
typedef struct TrafficReview TrafficReview;
#ifdef PAIR_OFFLINE_LAB
int traffic_review(enum TrafficScope scope,const TrafficSelection *rows,size_t count,
                   sqlite3_int64 now,TrafficReview **review,TrafficImpact *out);
int traffic_stage(TrafficReview *review,sqlite3_int64 now);
void traffic_close(TrafficReview *review);
int pair_rehearse(PairReview *review,sqlite3_int64 now,HistorySummary *out);
#endif
void pair_close(PairReview *review);
#endif
