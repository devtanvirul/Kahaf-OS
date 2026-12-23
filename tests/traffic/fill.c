/* Synthetic readings and collector state for the packaged panel test:
 *   fill DIRECTORY UP DOWN    readings for customer 1, device 1
 *   fill DIRECTORY MODE       state file only
 * The panel test adds its device today, and the store refuses readings from
 * before that. So a short-lived older registry backs the readings. */
#define _GNU_SOURCE
#include "../../backend/registry.h"
#include "../../policy/scheduler.h"
#include "../../policy/traffic_state.h"
#include "../../policy/usage_store.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <unistd.h>

static int older(sqlite3 **db)
{
    ChangeSet c={ENROLL,1,0,1,0,20260101,"Lab","01700",NULL,2,{20991231,31,5,500,0,false,false}};
    if (store_open("older.db",true,db) || registry_upgrade(*db) || registry_change(*db,&c)) return 1;
    c.change=ATTACH;
    c.expected=1;
    c.request=2;
    c.device=1;
    c.mac="02AB00000021";
    return registry_change(*db,&c) || sqlite3_close(*db) ||
        sqlite3_open_v2("older.db",db,SQLITE_OPEN_READONLY,NULL);
}

int main(int argc,char **argv)
{
    if (argc<3 || argc>8 || chdir(argv[1])) return 2;
    if (!strcmp(argv[2],"access")) { /* mode installed allowed denied [share], as the service writes them */
        struct timespec up;
        if (argc<7 || argc>8 || clock_gettime(CLOCK_BOOTTIME,&up)) return 1;
        AccessState s={.beat=up.tv_sec,.mode=(uint32_t)atoi(argv[3]),.installed=(uint32_t)atoi(argv[4]),
            .allowed=(uint32_t)atoi(argv[5]),.denied=(uint32_t)atoi(argv[6]),.day=20270114,
            .share=argc>7 ? (uint32_t)atoi(argv[7]) : 0};
        if (s.mode==ACCESS_SILENT) { s.mode=ACCESS_ACTIVE; s.beat-=ACCESS_STALE+1; }
        return !access_state_write(".",&s);
    }
    if (argc>4) return 2;
    int64_t now=time(NULL);
    if (argc==3) {
        struct timespec boot;
        if (clock_gettime(CLOCK_BOOTTIME,&boot)) return 1;
        TrafficState s={.beat=boot.tv_sec,.stamp=now,.mode=(uint32_t)atoi(argv[2]),.recording=1};
        return !traffic_state_write(".",&s);
    }
    sqlite3 *db=NULL,*registry=NULL;
    int fd=open("usage.db",O_CREAT|O_EXCL|O_WRONLY,0600);
    if (fd<0 || close(fd) || sqlite3_open("usage.db",&db) || schedule_init(db) ||
        !usage_upgrade(db) || older(&registry)) return 1;
    int64_t midnight=now-(now+21600)%86400;
    Snapshot s={.count=1,.rows={{.device=1,.binding=2,.mac="02AB00000021",.epoch=1}}};
    int64_t stamps[]={midnight-90000,midnight-86400,midnight};
    for (int i=0;i<3;i++) {
        s.stamp=stamps[i];
        s.rows[0].sequence=(uint64_t)i+1;
        if (i==2) {
            s.rows[0].up=strtoull(argv[2],NULL,10);
            s.rows[0].down=strtoull(argv[3],NULL,10);
        }
        int rc=usage_commit(db,registry,&s);
        if (rc) { fprintf(stderr,"commit %d: %d\n",i,rc); return 1; }
    }
    return sqlite3_close(registry) || unlink("older.db") || sqlite3_close(db);
}
