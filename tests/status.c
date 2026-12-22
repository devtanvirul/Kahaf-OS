/* Overview frames from fixture files. STATUS_ROOT is fixed at compile time. */
#define _GNU_SOURCE
#include "../native/status.h"
#include "../policy/clock_rule.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#define NONE UINT64_MAX
#define NET "sys/class/net/"
static Admin admin;
static Ticket ticket;
static StatusLinks links;
static unsigned char out[211];

static void save(const char *path,const char *data)
{
    char copy[128];
    snprintf(copy,sizeof copy,"%s",path);
    for (char *p=copy;(p=strchr(p,'/'));p++) {
        *p=0;
        (void)mkdir(copy,0700);
        *p='/';
    }
    (void)unlink(path);
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
    assert(fd>=0 && write(fd,data,strlen(data))==(ssize_t)strlen(data) && !close(fd));
}

static size_t ask(int op,sqlite3 *db,int day)
{
    unsigned char in[66]={1,(unsigned char)op};
    memcpy(in+2,&ticket,sizeof ticket);
    memset(out,0xa5,sizeof out);
    return status_request(&links,&admin,db,in,sizeof in,out,10,day);
}

static uint64_t at(const unsigned char *p)
{
    uint64_t v=0;
    for (int i=0;i<8;i++) v=v<<8|p[i];
    return v;
}

static uint64_t field(int i) { return at(out+1+8*i); }
static const char *model(void) { return (char *)out+89; }
static const char *release(void) { return (char *)out+153; }
static void sys(void) { assert(ask(42,NULL,0)==201 && !out[0]); }
static const unsigned char *row(int i)
{
    assert(ask(43,NULL,0)==100 && !out[0]);
    return out+1+33*i;
}

static void system_fields(void)
{
    sys();
    for (int i=0;i<=5;i++) assert(field(i)==NONE);
    assert(field(10)==NONE && !*model() && !*release());
    /* These come from kernel calls, so compare with the same calls. */
    struct statvfs fs;
    assert(!statvfs(".",&fs) && field(6)==(uint64_t)fs.f_blocks*fs.f_frsize && field(7)<=field(6));
    assert(field(8)>=(uint64_t)time(NULL)-5 && field(8)<=(uint64_t)time(NULL));
    struct timex tx={.modes=0};
    int clock=adjtimex(&tx);
    assert(field(9)==(clock<0 ? NONE : clock_rule(tx.status)));
    /* Fresh boot, healthy BusyBox router, other daemon, broken clock. */
    assert(!clock_rule(STA_UNSYNC) && clock_rule(STA_PLL|STA_UNSYNC));
    assert(clock_rule(0) && !clock_rule(STA_PLL|STA_CLOCKERR));

    save("proc/uptime","93784.59 1.00\n");
    save("proc/loadavg","0.07 1.50 12.99 1/80 4242\n");
    save("proc/meminfo","MemTotal:         250000 kB\nMemFree:  1 kB\nMemAvailable:     100000 kB\n");
    save("tmp/sysinfo/model","Cudy WR3000S v1\n");
    save("etc/openwrt_release","DISTRIB_ID='OpenWrt'\nDISTRIB_DESCRIPTION='OpenWrt 25.12.6 r1-abc'\nDISTRIB_TAINTS=''\n");
    save("sys/class/thermal/thermal_zone0/temp","48250\n");
    save("sys/class/thermal/thermal_zone1/temp","-1000\n");
    sys();
    assert(field(0)==93784 && field(1)==7 && field(2)==150 && field(3)==1299);
    assert(field(4)==256000000 && field(5)==102400000 && field(10)==273150+48250);
    assert(!strcmp(model(),"Cudy WR3000S v1") && !strcmp(release(),"OpenWrt 25.12.6 r1-abc"));

    const char *decimals[]={"","\n","1\n","1.5\n","1.555 2.00\n","-1.00 2.00\n"," 1.00 2.00\n","x","1.0x 2.00\n",
        "99999999999999999999.00 1.00\n","9223372036854775807.00 1.00\n"};
    for (size_t i=0;i<sizeof decimals/sizeof *decimals;i++) {
        save("proc/uptime",decimals[i]);
        save("proc/loadavg",decimals[i]);
        sys();
        for (int k=0;k<4;k++) assert(field(k)==NONE);
    }
    save("proc/loadavg","0.10 0.20\n");
    sys();
    assert(field(1)==NONE && field(2)==NONE && field(3)==NONE);

    save("proc/meminfo","MemTotal: 100 kB\nMemAvailable: 101 kB\n");
    sys();
    assert(field(4)==102400 && field(5)==NONE);
    save("proc/meminfo","MemTotal: 0 kB\nMemAvailable: 0 kB\n");
    sys();
    assert(field(4)==NONE && field(5)==NONE);
    const char *memory[]={"MemTotal: 9223372036854775807 kB\nMemAvailable: 1 kB\n","MemTotal: 100\nMemAvailable: 1 kB\n",
        "MemTotal: 100 MB\nMemAvailable: 1 kB\n","XMemTotal: 100 kB\nMemAvailable: 1 kB\n","MemTotal: -5 kB\nMemAvailable: 1 kB\n"};
    for (size_t i=0;i<sizeof memory/sizeof *memory;i++) {
        save("proc/meminfo",memory[i]);
        sys();
        assert(field(4)==NONE && field(5)==NONE);
    }
    save("proc/meminfo","MemTotal: 100 kB\nMemAvailable: 0 kB\n"); /* A real zero stays zero. */
    sys();
    assert(field(4)==102400 && field(5)==0);

    char big[9000];
    memset(big,'A',sizeof big);
    big[sizeof big-1]=0;
    const char *names[]={"","\n","caf\xc3\xa9\n","one\ntwo\n","tab\there\n","esc\x1b[31m\n",big,
        "A name that is far longer than the sixty-three bytes that fit in here\n"};
    for (size_t i=0;i<sizeof names/sizeof *names;i++) {
        save("tmp/sysinfo/model",names[i]);
        sys();
        assert(!*model());
    }
    save("tmp/sysinfo/model","<img src=x onerror=alert(1)>"); /* Inert text. The page escapes it. */
    sys();
    assert(!strcmp(model(),"<img src=x onerror=alert(1)>"));
    /* /tmp is shared. Never follow a link or block on a pipe. */
    save("tmp/secret","private");
    assert(!unlink("tmp/sysinfo/model") && !symlink("../secret","tmp/sysinfo/model"));
    sys();
    assert(!*model());
    assert(!unlink("tmp/sysinfo/model") && !mkfifo("tmp/sysinfo/model",0600));
    sys();
    assert(!*model());

    const char *versions[]={"DISTRIB_DESCRIPTION=\n","DISTRIB_DESCRIPTION=plain\n","DISTRIB_DESCRIPTION='open\n",
        "DISTRIB_DESCRIPTION='a' b\n","DISTRIB_DESCRIPTION=\"a\\\"b\"\n","DISTRIB_DESCRIPTION=''\n","DISTRIB_DESCRIPTION=",
        "XDISTRIB_DESCRIPTION='a'\n",
        "DISTRIB_DESCRIPTION='A description that is longer than forty-seven bytes'\n"};
    for (size_t i=0;i<sizeof versions/sizeof *versions;i++) {
        save("etc/openwrt_release",versions[i]);
        sys();
        assert(!*release());
    }
    save("etc/openwrt_release","DISTRIB_DESCRIPTION=\"Quoted 1\"");
    sys();
    assert(!strcmp(release(),"Quoted 1"));

    const char *heat[]={"","warm\n","150001\n","-50001\n","99999999999999999999\n","45000 x\n","--5\n"};
    save("sys/class/thermal/thermal_zone1/temp","x");
    for (size_t i=0;i<sizeof heat/sizeof *heat;i++) {
        save("sys/class/thermal/thermal_zone0/temp",heat[i]);
        sys();
        assert(field(10)==NONE);
    }
    save("sys/class/thermal/thermal_zone1/temp","0\n");
    sys();
    assert(field(10)==273150);
}

static void interfaces(void)
{
    for (int i=0;i<3;i++) {
        const unsigned char *r=row(i);
        assert(!r[0] && r[16]==LINK_UNSET && at(r+17)==NONE && at(r+25)==NONE);
    }
    char *names[]={"br-lan","client0","pppoe-wan"};
    status_links(&links,names);
    for (int i=0;i<3;i++) {
        const unsigned char *r=row(i);
        assert(!strcmp((const char *)r,names[i]) && r[16]==LINK_MISSING && at(r+17)==NONE);
    }
    save(NET "br-lan/operstate","up\n");
    save(NET "br-lan/statistics/rx_bytes","9223372036854775807\n");
    save(NET "br-lan/statistics/tx_bytes","0\n");
    const unsigned char *r=row(0);
    assert(r[16]==LINK_UP && at(r+17)==INT64_MAX && at(r+25)==0);
    save(NET "br-lan/statistics/rx_bytes","9223372036854775808\n");
    save(NET "br-lan/statistics/tx_bytes","12 13\n");
    r=row(0);
    assert(r[16]==LINK_UP && at(r+17)==NONE && at(r+25)==NONE);
    struct { const char *state,*carrier; int want; } cases[]={
        {"down\n",NULL,LINK_DOWN},{"lowerlayerdown\n",NULL,LINK_DOWN},{"notpresent\n",NULL,LINK_DOWN},
        {"dormant\n",NULL,LINK_UNKNOWN},{"",NULL,LINK_UNKNOWN},{"up",NULL,LINK_UNKNOWN},
        {"unknown\n",NULL,LINK_UNKNOWN},{"unknown\n","1\n",LINK_UP},{"unknown\n","0\n",LINK_DOWN},
        {"unknown\n","2\n",LINK_UNKNOWN},{"unknown\n","",LINK_UNKNOWN}};
    for (size_t i=0;i<sizeof cases/sizeof *cases;i++) {
        save(NET "pppoe-wan/operstate",cases[i].state);
        if (cases[i].carrier) save(NET "pppoe-wan/carrier",cases[i].carrier);
        assert(row(2)[16]==cases[i].want);
    }
    assert(row(1)[16]==LINK_MISSING);
    char *bad[]={"../br-lan","a/b","..",".x","lo","-x","sixteen-letters0","a b","a\nb","br-lan\"","$(id)","\xe0\xa6\x95"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        char *one[]={bad[i],"-",""};
        status_links(&links,one);
        r=row(0);
        assert(!r[0] && r[16]==LINK_UNKNOWN && at(r+17)==NONE);
        assert(row(1)[16]==LINK_UNSET && row(2)[16]==LINK_UNSET);
    }
}

static void enroll(sqlite3 *db,sqlite3_int64 id,Plan plan)
{
    ChangeSet c={ENROLL,id,0,1,0,20260101,"Synthetic","",NULL,2,plan};
    assert(!registry_change(db,&c));
}

static void customers(void)
{
    sqlite3 *db=NULL;
    assert(ask(44,NULL,20260110)==57);
    for (int i=0;i<7;i++) assert(field(i)==NONE);
    assert(!store_open("status.db",true,&db) && !registry_upgrade(db));
    assert(ask(44,db,20260110)==57 && !out[0]);
    for (int i=0;i<7;i++) assert(!field(i)); /* An empty store really is zero. */
    Plan plan={20260110,10,5,500,0,false,false};
    enroll(db,1,plan);
    enroll(db,2,plan);
    plan.fee=0;
    enroll(db,3,plan);
    plan.fee=500;
    plan.blocked=true;
    enroll(db,4,plan);
    plan.blocked=false;
    plan.grace=0;
    enroll(db,5,plan);
    enroll(db,6,plan);
    ChangeSet c={.change=ATTACH,.customer=1,.request=2,.expected=1,.day=20260101,.device=11,.mac="020000000001"};
    assert(!registry_change(db,&c));
    c=(ChangeSet){.change=ATTACH,.customer=6,.request=2,.expected=1,.day=20260101,.device=12,.mac="020000000002"};
    assert(!registry_change(db,&c));
    c=(ChangeSet){.change=RETIRE,.customer=6,.request=3,.expected=2,.day=20260101};
    assert(!registry_change(db,&c));
    /* total, active, grace, expired, free, blocked, devices. Paid through the 10th, five days of grace. */
    struct { int day; uint64_t want[7]; } days[]={
        {20260110,{5,3,0,0,1,1,1}},{20260111,{5,0,2,1,1,1,1}},{20260115,{5,0,2,1,1,1,1}},{20260116,{5,0,0,3,1,1,1}},
        {0,{5,NONE,NONE,NONE,NONE,NONE,1}}};
    for (size_t i=0;i<sizeof days/sizeof *days;i++) {
        assert(ask(44,db,days[i].day)==57);
        for (int k=0;k<7;k++) assert(field(k)==days[i].want[k]);
    }
    int before=sqlite3_total_changes(db);
    ask(44,db,20260110);
    assert(sqlite3_total_changes(db)==before && sqlite3_get_autocommit(db));
    /* An account without billing history hides the state counts only. */
    assert(!sqlite3_exec(db,"PRAGMA foreign_keys=OFF; INSERT INTO customer(id,name,phone,cap) VALUES(7,'','',1)",NULL,NULL,NULL));
    ask(44,db,20260110);
    assert(field(0)==6 && field(1)==NONE && field(5)==NONE && field(6)==1);
    assert(!sqlite3_exec(db,"DROP TABLE device",NULL,NULL,NULL));
    ask(44,db,20260110);
    assert(field(0)==6 && field(6)==NONE);
    assert(!sqlite3_close(db));
}

static void refused(void)
{
    unsigned char in[67]={1,42};
    memcpy(in+2,&ticket,sizeof ticket);
    for (int op=42;op<=44;op++) {
        in[1]=(unsigned char)op;
        assert(status_request(&links,&admin,NULL,in,65,out,10,0)==1 && out[0]==4);
        assert(status_request(&links,&admin,NULL,in,67,out,10,0)==1 && out[0]==4);
        for (int at=2;at<66;at+=63) {
            in[at]^=1;
            assert(status_request(&links,&admin,NULL,in,66,out,10,0)==1 && out[0]==2);
            in[at]^=1;
        }
    }
    /* Reading does not move the deadline, and the deadline is final. */
    assert(status_request(&links,&admin,NULL,in,66,out,99,0)==57 && admin.expires==100);
    assert(status_request(&links,&admin,NULL,in,66,out,100,0)==1 && out[0]==2);
    assert(status_request(&links,&admin,NULL,in,66,out,100,0)==1 && out[0]==2);
}

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    memset(&admin.live,7,sizeof admin.live);
    ticket=admin.live;
    admin.expires=100;
    system_fields();
    interfaces();
    customers();
    refused();
    puts("PASS overview frames, missing and malformed sources, overflow, link names, account totals and session deadline");
}
