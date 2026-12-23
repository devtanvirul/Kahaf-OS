#define _POSIX_C_SOURCE 200809L
#include "hours.h"
#include "follow.h"
#include "../policy/hours.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { DHAKA=21600, HOLD=1800 };

int64_t hours_end(int64_t utc) { return ((utc+DHAKA)/HOURS_SLOT+1)*HOURS_SLOT-DHAKA; }

/* The Dhaka day of a second, or some days before. */
static int date(int64_t utc,int back)
{
    time_t local=(time_t)(utc+DHAKA-(int64_t)back*86400);
    struct tm t;
    return gmtime_r(&local,&t) ? (t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday : 0;
}

void hours_batch(Hours *h,int64_t began,int64_t boot)
{
    if (h->end!=hours_end(began)) {
        if (!hours_save(h,boot,true)) fprintf(stderr,"kahaf-traffic: usage by hour of one part is lost\n");
        *h=(Hours){.end=hours_end(began)};
    }
    if (!h->unsaved) h->since=boot;
    h->unsaved=true;
}

void hours_add(Hours *h,sqlite3_int64 customer,uint64_t up,uint64_t down)
{
    size_t i=0;
    if (!up && !down) return;
    while (i<h->count && h->rows[i].customer!=customer) i++;
    if (i==METER_MAX) return;
    if (i==h->count) { h->count++; h->rows[i].customer=customer; h->rows[i].up=h->rows[i].down=0; }
    h->rows[i].up+=up;
    h->rows[i].down+=down;
}

static bool put(sqlite3_stmt *q,const Hours *h,sqlite3_int64 customer,uint64_t up,uint64_t down)
{
    return up<=INT64_MAX && down<=INT64_MAX && !sqlite3_bind_int(q,1,date(h->end-1,0)) &&
        !sqlite3_bind_int64(q,2,(h->end-1+DHAKA)%86400/HOURS_SLOT) &&
        !sqlite3_bind_int64(q,3,customer) && !sqlite3_bind_int64(q,4,(sqlite3_int64)up) &&
        !sqlite3_bind_int64(q,5,(sqlite3_int64)down) && sqlite3_step(q)==SQLITE_DONE && !sqlite3_reset(q);
}

static bool write_rows(const Hours *h)
{
    struct stat st;
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    char sql[80];
    bool made=lstat(HOURS_NAME,&st) && errno==ENOENT;
    if ((!made && !follow_private(HOURS_NAME,&st)) ||
        !follow_open(HOURS_NAME,SQLITE_OPEN_READWRITE|(made ? SQLITE_OPEN_CREATE : 0),&db)) return false;
    /* A power cut can leave an empty file here. */
    sqlite3_int64 tables=1;
    bool ok=!sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL) &&
        !follow_number(db,"SELECT count(*)+(SELECT application_id FROM pragma_application_id) FROM sqlite_schema",&tables) &&
        (tables || !sqlite3_exec(db,HOURS_SCHEMA,NULL,NULL,NULL)) && hours_known(db) &&
        !sqlite3_prepare_v2(db,"INSERT INTO hour VALUES(?,?,?,?,?) ON CONFLICT(day,slot,customer) DO UPDATE SET "
            "up=up+excluded.up,down=down+excluded.down",-1,&q,NULL) && put(q,h,0,0,0);
    for (size_t i=0;ok && i<h->count;i++) ok=put(q,h,h->rows[i].customer,h->rows[i].up,h->rows[i].down);
    sqlite3_finalize(q);
    snprintf(sql,sizeof sql,"DELETE FROM hour WHERE day<%d;COMMIT",date(h->end-1,HOURS_DAYS-1));
    ok=ok && !sqlite3_exec(db,sql,NULL,NULL,NULL);
    if (!sqlite3_get_autocommit(db)) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return !sqlite3_close(db) && ok;
}

bool hours_save(Hours *h,int64_t boot,bool now)
{
    if (!h->unsaved || (!now && boot-h->since<HOLD)) return true;
    if (!write_rows(h)) return false;
    /* The part goes on. What comes next is added to the saved rows. */
    h->unsaved=false;
    h->count=0;
    return true;
}
