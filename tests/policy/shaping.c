#define _GNU_SOURCE
#include <sys/timerfd.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/wait.h>
#include "../../policy/epoch6.h"
#include <assert.h>
#include <string.h>

static void snapshot(LeaseTable *table,unsigned rev,time_t now,time_t expiry,bool reuse)
{
    FILE *f=tmpfile();
    assert(f);
    fprintf(f,"%lld 02:ab:00:00:00:01 192.0.2.2 * *\n",(long long)now+90);
    fprintf(f,"%lld 02:ab:00:00:00:02 192.0.2.%d * *\n",(long long)now+90,reuse ? 4 : 3);
    if (!reuse) fprintf(f,"%lld 02:ab:00:00:00:03 192.0.2.4 * *\n",(long long)expiry);
    rewind(f);
    assert(lease_update(table,f,0xc0000201u,rev,now)==LEASE_OK);
    assert(!fclose(f));
}

static void publish(time_t start,int duration)
{
    FILE *f=fopen("next","wx");
    assert(f);
    fprintf(f,"%lld 02:ab:00:00:00:01 192.0.2.2 * *\n",(long long)start+90);
    fprintf(f,"%lld 02:ab:00:00:00:02 192.0.2.3 * *\n",(long long)start+90);
    if (duration) fprintf(f,"%lld 02:ab:00:00:00:03 192.0.2.4 * *\n",(long long)start+duration);
    else fputs("truncated",f);
    assert(!fclose(f) && !rename("next","leases.1"));
}

static void check_update(int fd,sqlite3 *db,ShapingLease *leases,ShapingEvidence *e,size_t expected)
{
    FILE *q=tmpfile(),*r=tmpfile();
    assert(q && r && !shaping_watch_next(fd,1,db,leases,3,e,q,r));
    assert(e->v4->count==expected && (ftell(q)>0)==(expected>0));
    char buf[4096]={0};
    rewind(r);
    assert(fread(buf,1,sizeof buf-1,r)>0 && strstr(buf,"counter drop"));
    assert((strstr(buf,"counter accept")!=NULL)==(expected>0));
    assert(!fclose(q) && !fclose(r));
}

static void timed(sqlite3 *db,ShapingLease *leases,const char *queue,const char *rules)
{
    time_t start=time(NULL);
    int fd=timerfd_create(CLOCK_REALTIME,TFD_CLOEXEC);
    assert(start>0 && fd>=0);
    LeaseTable table={0};
    Binding6 v6[3]={0};
    for (int i=0;i<3;i++)
        v6[i]=(Binding6){.address={0x20,1,0xd,0xb8,0,1,[15]=i+2},
            .station={2,0xab,0,0,0,i+1},.origin=DHCP6_RESOLVED,.interface=3,
            .expires=start+90,.confirmed=true};
    ShapingEvidence e={&table,v6,3,3,start,0,0};
    int cwd=open(".",O_RDONLY|O_DIRECTORY);
    char path[]="/tmp/kahaf-lease-XXXXXX";
    assert(cwd>=0 && mkdtemp(path) && !chdir(path));
    publish(start,3);
    check_update(fd,db,leases,&e,3);
    publish(start,0);
    check_update(fd,db,leases,&e,0);
    publish(start,3);
    assert(!close(fd));
    fd=timerfd_create(CLOCK_REALTIME,TFD_CLOEXEC);
    table=(LeaseTable){0};
    assert(fd>=0);
    check_update(fd,db,leases,&e,3);
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        usleep(300000);
        publish(start,7);
        _exit(0);
    }
    check_update(fd,db,leases,&e,3);
    int status;
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
    assert(table.items[2].expires==(uint64_t)start+7 && e.now<(uint64_t)start+3);
    puts("PASS stable lease-file rescan, malformed withdrawal and watcher restart");

    assert(!rates_append(db,leases[0].owner,3,&(Rates){1,20261221,4,4,2}));
    assert(!fchdir(cwd));
    FILE *q=fopen(queue,"wx"),*r=fopen(rules,"wx");
    assert(!chdir(path));
    assert(q && r && !shaping_watch_next(fd,1,db,leases,3,&e,q,r));
    assert(!unlink("leases.1") && !fchdir(cwd) && !close(cwd) && !rmdir(path));
    assert(e.now>=(uint64_t)start+7 && e.now<(uint64_t)start+10);
    assert(!fclose(q) && !fclose(r));
    struct itimerspec remaining;
    assert(!timerfd_gettime(fd,&remaining) && remaining.it_value.tv_sec>0);
    assert(!close(fd));
    puts("PASS timer rearmed after DHCP renewal and fired on extended deadline");
}

static void lifetime6(sqlite3 *db,ShapingLease *leases)
{
    time_t start=time(NULL);
    int fd=timerfd_create(CLOCK_REALTIME,TFD_CLOEXEC);
    assert(start>0 && fd>=0);
    assert(!rates_append(db,leases[0].owner,3,&(Rates){1,20261221,4,4,2}));
    assert(!rates_append(db,leases[2].owner,2,&(Rates){1,20261221,6,5,2}));
    LeaseTable table={0};
    snapshot(&table,1,start,start+90,false);
    Binding6 rows[4]={0};
    for (int i=0;i<3;i++)
        rows[i]=(Binding6){.address={0x20,1,0xd,0xb8,0,1,[15]=i+2},
            .station={2,0xab,0,0,0,i+1},.origin=DHCP6_RESOLVED,.interface=3,
            .expires=start+90,.confirmed=true};
    ShapingFeed6 feed={0};
    ShapingEvidence e={&table,NULL,0,3,start,0,0};
    sqlite3 *state=NULL;
    sqlite3_int64 epoch=0;
    int flags=SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW;
    assert(!sqlite3_open_v2("epoch.db",&state,flags|SQLITE_OPEN_CREATE,NULL));
    assert(!epoch6_init(state) && !epoch6_start(state,start,&epoch));
    rows[2].expires=start+2;
    assert(!epoch6_apply(state,epoch,&feed,&e,1,start,rows,3));
    assert(!shaping_timer_arm(fd,&e));
    rows[2].expires=start+4;
    assert(!epoch6_apply(state,epoch,&feed,&e,2,start,rows,3));
    assert(!shaping_timer_arm(fd,&e));
    assert(shaping_receive6(&feed,&e,1,start,rows,3)==STALE);
    assert(shaping_receive6(&feed,&e,3,start+1,rows,3)==BAD_INPUT);
    FILE *q=fopen("expired6","wx"),*r=fopen("denied6","wx");
    assert(q && r && !shaping_deadline6(fd,db,leases,3,&e,q,r));
    assert(e.now>=rows[2].expires && lease_lookup(&table,rows[2].station,e.now));
    assert(!fclose(q) && !fclose(r));
    struct itimerspec timer;
    assert(!timerfd_gettime(fd,&timer) && timer.it_value.tv_sec>0);
    rows[2].expires=start+90;
    assert(shaping_receive6(&feed,&e,3,start,rows,3)==STALE);
    assert(e.v6[2].expires<=e.now);
    rows[3]=rows[2];
    rows[3].station[5]=8;
    rows[3].expires=e.now+2;
    assert(!epoch6_apply(state,epoch,&feed,&e,3,e.now,rows,4));
    assert(!shaping_timer_arm(fd,&e));
    q=fopen("conflict6","wx");
    r=fopen("blocked6","wx");
    assert(q && r && !shaping_deadline6(fd,db,leases,3,&e,q,r));
    assert(e.now>=rows[3].expires && !e.v6[2].confirmed);
    assert(!fclose(q) && !fclose(r));
    assert(shaping_receive6(&feed,&e,3,e.now,rows,3)==STALE);
    assert(epoch6_apply(state,epoch,&feed,&e,4,e.now,NULL,1)==BAD_INPUT && !e.count);
    assert(epoch6_apply(state,epoch,&feed,&e,4,e.now,rows,3)==STALE);
    assert(!epoch6_apply(state,epoch,&feed,&e,5,e.now,NULL,0) && !e.count);
    assert(!sqlite3_close(state));
    state=NULL;
    feed=(ShapingFeed6){0};
    e.v6=NULL;
    assert(!sqlite3_open_v2("epoch.db",&state,flags,NULL));
    sqlite3_int64 prior=epoch;
    assert(!epoch6_start(state,e.now,&epoch) && epoch>prior);
    assert(epoch6_apply(state,prior,&feed,&e,6,e.now,rows,3)==STALE && !e.count);
    q=fopen("restart6","wx");
    r=fopen("restart-rules6","wx");
    assert(q && r && !shaping_refresh6(db,leases,3,&e,q,r));
    assert(!fclose(q) && !fclose(r));
    assert(!epoch6_apply(state,epoch,&feed,&e,1,e.now,rows,2));
    q=fopen("other6","wx");
    r=fopen("other-rules6","wx");
    assert(q && r && !shaping_refresh6(db,leases,3,&e,q,r));
    assert(!fclose(q) && !fclose(r));
    puts("PASS real extended IPv6 deadline, delayed evidence rejection and latched conflict");
    FILE *ready=fopen("withdrawn6","wx");
    assert(ready && !fclose(ready));
    while (access("renew6",F_OK)) usleep(20000);
    time_t now=time(NULL);
    assert(now>0 && (uint64_t)now>=e.now);
    e.now=now;
    rows[2].origin=SLAAC_CONFIRMED;
    assert(!epoch6_apply(state,epoch,&feed,&e,2,e.now,rows,3));
    assert(!sqlite3_close(state));
    puts("PASS restarted IPv6 feed rejected the old writer and resumed from new evidence");
    q=fopen("recovered6","wx");
    r=fopen("approved6","wx");
    assert(q && r && !shaping_refresh6(db,leases,3,&e,q,r));
    assert(!shaping_timer_arm(fd,&e) && !fclose(q) && !fclose(r) && !close(fd));
}

int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    bool timer=argc==5 && !strcmp(argv[2],"--timer");
    bool timer6=argc==4 && !strcmp(argv[2],"--timer6");
    assert((timer || timer6 || argc==14) && !store_open(argv[1],true,&db) && !registry_upgrade(db) && !rates_init(db));
    const int day=20261221;
    const sqlite3_int64 big=9007199254740993LL;
    ShapingLease leases[]={{big,1,2,"02AB00000001"},{big,2,3,"02AB00000002"},{1,3,4,"02AB00000003"}};
    for (int i=0;i<3;i++) {
        ChangeSet edit={.change=ENROLL,.customer=leases[i].owner,.request=1,.day=day,
                        .name="isolated",.phone="",.cap=2,.plan={day,21,5,0,0,false,false}};
        if (i!=1) assert(!registry_change(db,&edit));
        edit.change=ATTACH;
        edit.expected=i==1 ? 2 : 1;
        edit.request=edit.expected+1;
        edit.device=leases[i].device;
        edit.mac=leases[i].mac;
        assert(!registry_change(db,&edit));
    }
    assert(!rates_append(db,big,3,&(Rates){0,day,4,2,1}));
    assert(!rates_append(db,1,2,&(Rates){0,day,0,5,2}));
    if (timer6) {
        assert(!chdir(argv[3]));
        lifetime6(db,leases);
        assert(!sqlite3_close(db));
        return 0;
    }
    if (timer) {
        timed(db,leases,argv[3],argv[4]);
        assert(!sqlite3_close(db));
        return 0;
    }
    LeaseTable table={0};
    Binding6 bindings[4]={0};
    FILE *source=tmpfile();
    assert(source);
    for (int i=0;i<3;i++) {
        fprintf(source,"%d 02:ab:00:00:00:0%d 192.0.2.%d * *\n",i==2 ? 102 : 200,i+1,i+2);
        bindings[i]=(Binding6){.address={0x20,1,0xd,0xb8,0,1,[15]=i+2},
            .station={2,0xab,0,0,0,i+1},.origin=DHCP6_RESOLVED,.interface=3,
            .expires=201,.confirmed=true};
    }
    rewind(source);
    assert(lease_update(&table,source,0xc0000201u,1,100)==LEASE_OK);
    assert(!fclose(source));
    ShapingEvidence evidence={&table,bindings,3,3,101,0,0};
    FILE *f=tmpfile();
    assert(f);
    leases[1].host=2;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==EXISTS);
    leases[1].host=3;
    leases[0].mac[2]='F';
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE && !ftell(f));
    leases[0].mac[2]='A';
    bindings[3]=bindings[0];
    bindings[3].station[5]=8;
    evidence.count=4;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE);
    evidence.count=3;
    bindings[1].confirmed=false;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE);
    bindings[1].confirmed=true;
    table.items[2].conflict=true;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE && !ftell(f));
    table.items[2].conflict=false;
    assert(!shaping_batch(db,leases,3,&evidence,f,NULL));
    rewind(f);
    char buf[4096]={0};
    assert(fread(buf,1,sizeof buf-1,f)>0);
    assert(strstr(buf,"labwan parent 1:1 fq_codel limit 16 flows 256") && strstr(buf,"labcust parent 1:1 fq_codel limit 32 flows 256"));
    assert(strstr(buf,"rate 4mbit ceil 4mbit prio 0") && strstr(buf,"rate 5mbit ceil 5mbit prio 6"));
    assert(!strstr(buf,"dst_ip 192.0.2.4") && strstr(buf,"src_ip 2001:db8:1::4/128 classid 1:2"));
    FILE *classifier=fopen(argv[4],"wx");
    assert(classifier && !fclose(f));
    assert(!shaping_batch(db,leases,3,&evidence,stdout,classifier));
    assert(!fclose(classifier));
    evidence.pool_up=4;
    for (int i=0;i<2;i++) {
        assert(!rates_append(db,big,3,&(Rates){1+i,day,4,4,1+i}));
        assert(!rates_append(db,1,2,&(Rates){1+i,day,0,4,2-i}));
        FILE *pool=fopen(argv[i+2],"wx");
        assert(pool && !shaping_batch(db,leases,3,&evidence,pool,NULL) && !fclose(pool));
    }
    /* A bounded old-owner download class distinct from the successor. */
    assert(!rates_append(db,1,2,&(Rates){3,day,6,5,2}));
    evidence.pool_up=0;
    FILE *original=fopen(argv[12],"wx");
    assert(original && !shaping_neighbor_rules(db,leases+2,&evidence,original) && !fclose(original));
    FILE *prior=fopen(argv[11],"wx");
    assert(prior && !shaping_batch(db,leases,3,&evidence,prior,NULL) && !fclose(prior));
    /* Only the second owner expires at the boundary. IPv6 evidence still
     * exists, but cannot independently preserve a dual-stack grant. */
    evidence.now=102;
    evidence.pool_up=0;
    FILE *expiry=fopen(argv[7],"wx"),*survivors=fopen(argv[8],"wx");
    assert(expiry && survivors);
    assert(shaping_batch(db,leases,3,&evidence,expiry,survivors)==STALE);
    assert(!ftell(expiry) && !ftell(survivors));
    assert(!shaping_refresh(db,leases,3,&evidence,expiry,survivors));
    assert(!fclose(expiry) && !fclose(survivors));
    /* The surviving account's second device takes the expired address.
     * Its previous address must disappear and the former owner must lose. */
    LeaseTable moved={0};
    snapshot(&moved,1,102,0,true);
    Binding6 moved6[2]={bindings[0],bindings[1]};
    moved6[1].address[15]=4;
    ShapingEvidence reuse={&moved,moved6,2,3,102,0,0};
    ShapingLease next[3]={leases[0],leases[1],leases[2]};
    next[1].host=4;
    /* IPv4 renewal cannot authorize a still-conflicting IPv6 owner. */
    Binding6 contested[3]={moved6[0],moved6[1],bindings[2]};
    ShapingEvidence conflict={&moved,contested,3,3,102,0,0};
    FILE *check=tmpfile();
    assert(check && shaping_batch(db,next,2,&conflict,check,NULL)==STALE && !ftell(check));
    FILE *admit=fopen(argv[13],"wx");
    assert(admit && shaping_neighbor_rules(db,next+1,&conflict,admit)==STALE);
    assert(shaping_neighbor_rules(db,leases+2,&reuse,admit)==STALE && !ftell(admit));
    assert(!shaping_neighbor_rules(db,next+1,&reuse,admit) && !fclose(admit));
    contested[2].expires=102;
    assert(!shaping_batch(db,next,2,&conflict,check,NULL) && ftell(check)>0);
    assert(!fclose(check));
    FILE *rq=fopen(argv[9],"wx"),*rr=fopen(argv[10],"wx");
    assert(rq && rr && !shaping_refresh(db,next,3,&reuse,rq,rr));
    assert(!fclose(rq) && !fclose(rr));
    /* Retire the second owner’s only binding. Rebind station 2,
     * renew the DHCP snapshot and change the remaining account rate. */
    ChangeSet edit={.change=DETACH,.customer=1,.device=3,.expected=2,.request=3,.day=day};
    assert(!registry_change(db,&edit));
    edit=(ChangeSet){.change=REPLACE_MAC,.customer=big,.device=2,.expected=3,.request=4,
                     .day=day,.mac="02AB00000012"};
    assert(!registry_change(db,&edit));
    evidence.pool_up=0;
    evidence.now=102;
    FILE *batch=fopen(argv[5],"wx"),*replacement=fopen(argv[6],"wx");
    assert(batch && replacement);
    assert(shaping_batch(db,leases,3,&evidence,batch,replacement)==STALE);
    strcpy(leases[1].mac,edit.mac);
    assert(shaping_batch(db,leases,2,&evidence,batch,replacement)==STALE);
    assert(!ftell(batch) && !ftell(replacement));
    source=tmpfile();
    assert(source && fputs("200 02:ab:00:00:00:01 192.0.2.2 * *\n"
                           "200 02:ab:00:00:00:12 192.0.2.3 * *\n",source)>=0);
    rewind(source);
    assert(lease_update(&table,source,0xc0000201u,2,102)==LEASE_OK);
    assert(!fclose(source));
    bindings[1].station[5]=0x12;
    evidence.count=2;
    assert(!rates_append(db,big,4,&(Rates){3,day,6,3,0}));
    assert(!shaping_batch(db,leases,2,&evidence,batch,replacement));
    assert(!fclose(batch) && !fclose(replacement));
    evidence.now=200;
    assert(shaping_batch(db,leases,3,&evidence,stdout,NULL)==STALE);
    FILE *empty=tmpfile(),*deny=tmpfile();
    assert(empty && deny && !shaping_refresh(db,leases,2,&evidence,empty,deny));
    assert(!ftell(empty));
    rewind(deny);
    memset(buf,0,sizeof buf);
    assert(fread(buf,1,sizeof buf-1,deny)>0 && !strstr(buf,"counter accept") &&
           strstr(buf,"counter drop"));
    assert(!fclose(empty) && !fclose(deny));
    assert(!sqlite3_close(db));
}
