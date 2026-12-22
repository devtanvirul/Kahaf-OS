#define _GNU_SOURCE
#include "../../policy/epoch6.h"
#include <assert.h>
#include <sys/wait.h>
#include <unistd.h>

static sqlite3 *open_state(const char *path,int create)
{
    sqlite3 *db=NULL;
    assert(!sqlite3_open_v2(path,&db,SQLITE_OPEN_READWRITE |
        (create ? SQLITE_OPEN_CREATE : 0) | SQLITE_OPEN_NOFOLLOW,NULL));
    assert(!sqlite3_exec(db,"PRAGMA synchronous=FULL",NULL,NULL,NULL));
    return db;
}

static void interrupt_writer(const char *path,int after)
{
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        sqlite3 *db=open_state(path,0);
        if (after) {
            sqlite3_int64 epoch=0;
            assert(!epoch6_start(db,102,&epoch) && epoch==2);
        } else {
            assert(!sqlite3_exec(db,"BEGIN IMMEDIATE;UPDATE fence6 SET epoch=99,stamp=900;",
                                 NULL,NULL,NULL));
            assert(!sqlite3_db_cacheflush(db));
        }
        _exit(0); /* Simulate process loss, no connection cleanup. */
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
}

int main(int argc,char **argv)
{
    assert(argc==2);
    sqlite3 *db=open_state(argv[1],1);
    sqlite3_int64 first=0,epoch=0;
    assert(epoch6_start(db,100,&first)==DB_ERROR);
    assert(!epoch6_init(db) && epoch6_init(db)==DB_ERROR);
    assert(!epoch6_start(db,100,&first) && first==1);
    LeaseTable table={0};
    ShapingEvidence e={.v4=&table,.interface=3,.now=100};
    Binding6 row={.station={2,0xab,0,0,0,3},.address={0x20,1,0xd,0xb8,0,1,[15]=4},
        .origin=DHCP6_RESOLVED,.interface=3,.expires=160,.confirmed=true};
    ShapingFeed6 feed={0};
    assert(!epoch6_apply(db,first,&feed,&e,1,100,&row,1) && e.count==1);
    feed=(ShapingFeed6){0};
    assert(epoch6_apply(db,first,&feed,&e,1,100,&row,1)==STALE && !e.count);
    assert(epoch6_apply(db,first,&feed,&e,2,100,NULL,1)==BAD_INPUT && !e.count);
    assert(epoch6_apply(db,first,&feed,&e,2,100,&row,1)==STALE && !e.count);
    assert(!epoch6_apply(db,first,&feed,&e,3,100,&row,1));
    assert(!sqlite3_close(db));
    interrupt_writer(argv[1],0);
    interrupt_writer(argv[1],1);
    db=open_state(argv[1],0);
    assert(epoch6_start(db,101,&epoch)==STALE && !epoch);
    assert(!epoch6_start(db,102,&epoch) && epoch==3);
    feed=(ShapingFeed6){0};
    e.now=102;
    assert(epoch6_apply(db,first,&feed,&e,99,102,&row,1)==STALE && !e.count);
    assert(epoch6_apply(db,2,&feed,&e,1,102,&row,1)==STALE && !e.count);
    sqlite3 *lock=open_state(argv[1],0);
    assert(!sqlite3_exec(lock,"BEGIN IMMEDIATE",NULL,NULL,NULL));
    assert(epoch6_apply(db,epoch,&feed,&e,1,102,&row,1)==DB_ERROR && !e.count);
    assert(!sqlite3_exec(lock,"ROLLBACK",NULL,NULL,NULL) && !sqlite3_close(lock));
    assert(!epoch6_apply(db,epoch,&feed,&e,1,102,&row,1) && e.count==1);
    assert(!sqlite3_exec(db,"UPDATE fence6 SET epoch=9223372036854775807",NULL,NULL,NULL));
    assert(epoch6_start(db,103,&epoch)==STALE && !epoch);
    assert(!sqlite3_exec(db,"DELETE FROM fence6",NULL,NULL,NULL));
    assert(epoch6_start(db,104,&epoch)==STALE && !epoch);
    assert(!sqlite3_close(db));
    puts("PASS IPv6 epoch, pre/post commit interruption, stale worker, rollback, busy, missing and exhausted state");
}
