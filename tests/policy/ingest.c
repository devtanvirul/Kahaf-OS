#include "../../policy/ingest.h"
#include "../../policy/usage_store.h"
#include "../../policy/pages.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const sqlite3_int64 midnight=1798740000;
static Meter map[]={{3,2,2,"020000000003",1,1},{6,5,2,"020000000006",1,1}};
static sqlite3 *db,*registry;

static int send_sample(sqlite3_int64 stamp,const char *data)
{
    return ingest_usage(db,registry,stamp,map,2,data,strlen(data));
}

static void verify(sqlite3 *reader,int owner,uint64_t up,uint64_t down)
{
    UsagePages pages={0};
    UsagePage page;
    assert(!usage_devices(reader,owner,midnight-1,REPORT_DAY,0,1,&pages,&page));
    assert(page.count==1 && !page.more && page.rows[0].device==owner);
    assert(page.account.up==up && page.account.down==down);
    assert(page.rows[0].period.up==up && page.rows[0].period.down==down);
}

/* Consume the unprivileged console stream as the guest runs. Only the
 * isolated test maps the two capture points to a fixed Dhaka midnight. */
static char *next_row(char *row,int capacity,int live)
{
    if (!live) return fgets(row,capacity,stdin);
    char line[4096];
    while (fgets(line,sizeof line,stdin)) {
        if (strncmp(line,"RAW_METER ",10)) continue;
        assert(strlen(line+10)<(size_t)capacity && strchr(line,'\n'));
        strcpy(row,line+10);
        return row;
    }
    return NULL;
}

int main(int argc,char **argv)
{
    int live=argc==4 && !strcmp(argv[3],"--live");
    assert(argc==3 || live);
    assert(!sqlite3_open_v2(argv[1],&registry,SQLITE_OPEN_READONLY,NULL));
    assert(!sqlite3_open(argv[2],&db) && !schedule_init(db));
    char a[64],b[64],sample[128];
    assert(next_row(a,sizeof a,live) && next_row(b,sizeof b,live));
    snprintf(sample,sizeof sample,"%s%s",a,b);
    assert(send_sample(midnight-1,sample)==SQLITE_MISMATCH);
    assert(usage_upgrade(db));
    assert(!send_sample(midnight-1,sample));
    assert(!sqlite3_close(db));
    assert(!sqlite3_open_v2(argv[2],&db,SQLITE_OPEN_READWRITE,NULL));
    assert(!send_sample(midnight-1,sample));
    for (int i=0;i<2;i++) map[i].sequence++;
    if (!live) {
        const char *bad[]={"3 9 2\n","3 9 2\n3 1 2\n","3 9 2\n8 1 2\n",
            "3 9 2\n6 -1 2\n","3 9 2\n6 1 02\n","3 9 2\n6 1 2\nX",
            "3 9 2\n6 1 2","3 9 2\n6 9223372036854775808 2\n"};
        for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(send_sample(midnight,bad[i]));
    }
    assert(next_row(a,sizeof a,live) && next_row(b,sizeof b,live));
    snprintf(sample,sizeof sample,"%s%s",b,a);
    if (!live) {
        assert(send_sample(midnight+1,sample)==SQLITE_NOTFOUND);
        map[1].binding++;
        assert(send_sample(midnight,sample));
        map[1].binding--;
    }
    assert(!send_sample(midnight,sample));
    assert(!sqlite3_close(db));
    assert(!sqlite3_open_v2(argv[2],&db,SQLITE_OPEN_READWRITE,NULL));
    assert(!send_sample(midnight,sample));
    if (!live) assert(send_sample(midnight,"3 1 2\n6 0 0\n"));
    assert(!sqlite3_close(db));
    assert(!sqlite3_open_v2(argv[2],&db,SQLITE_OPEN_READONLY,NULL));
    verify(db,2,276,476);
    verify(db,5,676,876);
    assert(!sqlite3_close(db) && !sqlite3_close(registry));
    if (live) {
        puts("PASS live OpenWrt counter stream to versioned ledger and report pages");
        fflush(stdout);
    }
    assert(!next_row(a,sizeof a,live) && feof(stdin) && !ferror(stdin));
    puts("PASS raw counter ingestion, binding, restart, replay and exact report totals");
}
