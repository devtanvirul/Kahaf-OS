#include "ingest.h"
#include "usage_store.h"

static bool decimal(const char **at,const char *end,char delimiter,uint64_t *out)
{
    const char *start=*at;
    uint64_t n=0;
    while (*at<end && **at>='0' && **at<='9') {
        unsigned digit=(unsigned)(**at-'0');
        if (n>((uint64_t)INT64_MAX-digit)/10) return false;
        n=10*n+digit;
        (*at)++;
    }
    if (*at==start || (*at-start>1 && *start=='0') ||
        *at==end || **at!=delimiter) return false;
    (*at)++;
    *out=n;
    return true;
}

static int observed(void *context,sqlite3_int64 requested,Snapshot *out)
{
    const Snapshot *sample=context;
    /* Do not backdate a late counter into an unobserved midnight boundary. */
    if (requested!=sample->stamp) return SQLITE_NOTFOUND;
    *out=*sample;
    return SQLITE_OK;
}

int ingest_usage(sqlite3 *db,sqlite3 *registry,sqlite3_int64 stamp,
                 const Meter *map,size_t count,const char *data,size_t bytes)
{
    if (!db || !registry || !map || !data || !count || count>256 ||
        !bytes || bytes>60*count) return SQLITE_MISUSE;
    Snapshot sample={.stamp=stamp,.count=count};
    const char *at=data,*end=data+bytes;
    for (size_t i=0;i<count;i++) {
        uint64_t key,up,down;
        if (!decimal(&at,end,' ',&key) || !key ||
            !decimal(&at,end,' ',&up) || !decimal(&at,end,'\n',&down)) return SQLITE_MISMATCH;
        size_t j=0;
        while (j<count && map[j].key!=key) j++;
        if (j==count || sample.rows[j].mac || !map[j].mac) return SQLITE_CONSTRAINT;
        const Meter *m=&map[j];
        sample.rows[j]=(Counter){m->device,m->binding,m->mac,m->epoch,m->sequence,up,down};
    }
    if (at!=end) return SQLITE_MISMATCH;
    if (!usage_current(db)) return SQLITE_MISMATCH;
    return usage_tick(db,registry,stamp,true,observed,&sample);
}
