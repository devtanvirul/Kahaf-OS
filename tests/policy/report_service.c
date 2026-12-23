#include "../../policy/report_service.h"
#include "../../policy/scheduler.h"
#include "../../policy/usage_store.h"
#include "../../native/credentials.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static ReportService s;
static const int64_t wall=1798739999;
static unsigned char in[INPUT+1],out[OUTPUT],ticket[64];
static const sqlite3_int64 big=9007199254740993LL;

static int capture(void *context,sqlite3_int64 requested,Snapshot *out)
{
    char (*mac)[13]=context;
    out->stamp=requested;
    out->count=7;
    for (int i=0;i<7;i++) {
        sqlite3_int64 device=i==6 ? big : i+1;
        bool final=requested==wall;
        out->rows[i]=(Counter){device,i+2,mac[i],1,final ? 2 : 1,
            final ? device : 0,final ? 10 : 0};
    }
    return SQLITE_OK;
}

static void fixture(int dir)
{
    sqlite3 *w=NULL;
    assert(!store_open("billing.db",true,&w) && !registry_upgrade(w));
    ChangeSet c={ENROLL,1,0,1,0,20260101,"Lab","",NULL,8,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(w,&c));
    c.customer=big;
    assert(!registry_change(w,&c));
    char mac[7][13];
    for (int i=1;i<=7;i++) {
        strcpy(mac[i-1],"02AB00000000");
        mac[i-1][11]=(char)('0'+i);
        ChangeSet device={.change=ATTACH,.customer=1,.expected=i,.request=i+1,
            .device=i==7 ? big : i,.day=20260101,.mac=mac[i-1]};
        assert(!registry_change(w,&device));
    }
    assert(!sqlite3_close(w));
    assert(!sqlite3_open("usage.db",&w) && !schedule_init(w));
    sqlite3 *registry=NULL;
    assert(!sqlite3_open_v2("billing.db",&registry,SQLITE_OPEN_READONLY,NULL));
    assert(!usage_tick(w,registry,wall-60,true,capture,mac));
    assert(!usage_tick(w,registry,wall,true,capture,mac));
    assert(!sqlite3_close(registry));
    assert(usage_upgrade(w) && usage_current(w));
    assert(!sqlite3_close(w));
    /* Change the registry after capture. Keep historical accounting intact. */
    assert(!store_open("billing.db",false,&w));
    ChangeSet change={.change=DETACH,.customer=1,.expected=8,.request=9,
                      .device=2,.day=20261231};
    assert(!registry_change(w,&change));
    change=(ChangeSet){.change=REPLACE_MAC,.customer=1,.expected=9,.request=10,
                       .device=big,.day=20261231,.mac="02AB000000AA"};
    assert(!registry_change(w,&change));
    change=(ChangeSet){.change=ATTACH,.customer=1,.expected=10,.request=11,
                       .device=8,.day=20261231,.mac="02AB00000002"};
    assert(!registry_change(w,&change));
    Entry entry;
    assert(!store_apply(w,1,0,1,20260101,PAY,500,AUTO,&entry));
    assert(!store_apply(w,1,1,2,20260101,CORRECT,750,AUTO,&entry));
    assert(!store_apply(w,1,2,3,20260101,UNDO,0,AUTO,&entry));
    assert(!store_apply(w,1,3,4,20260101,PAY,625,AUTO,&entry));
    assert(!sqlite3_close(w));
    assert(provision(dir,"init"));
}

static void expect(size_t n,int64_t now,int code)
{
    memset(out,0x55,sizeof out);
    assert(report_request(&s,in,n,out,now,wall)==(code ? 1u : REPORT_PACKET));
    assert(out[0]==code);
    if (code) for (int i=1;i<OUTPUT;i++) assert(!out[i]);
}

static void login(const char *password,int64_t now)
{
    in[0]=1;
    in[1]=1;
    memcpy(in+2,password,strlen(password));
    assert(report_request(&s,in,2+strlen(password),out,now,wall)==65 && !out[0]);
    memcpy(ticket,out+1,64);
}

static void first(void)
{
    memset(in,0,sizeof in);
    in[0]=1;
    in[1]=5;
    memcpy(in+2,ticket,64);
    in[73]=1;
    in[82]=3;
}

int main(int argc,char **argv)
{
    assert(argc==2);
    umask(0077);
    int dir=state_lock(argv[1]);
    assert(dir>=0);
    fixture(dir);
    assert(!sqlite3_open_v2("billing.db",&s.billing,SQLITE_OPEN_READONLY,NULL));
    assert(!sqlite3_open_v2("usage.db",&s.ledger,SQLITE_OPEN_READONLY,NULL));
    /* Use a separate real verifier for deterministic clock and wire tests. */
    const char *pw="isolated service test credential";
    assert(!admin_provision(pw,&s.verifier));
    first();
    expect(85,1,2);
    in[1]=7;
    expect(82,1,2);
    login(pw,10);
    first();
    in[1]=7;
    assert(report_request(&s,in,82,out,10,wall)==81 && !out[0]);
    assert(out[8]==1 && out[16]==4 && out[24]==PAY && out[64]==125);
    in[1]=8;
    in[81]=2;
    in[82]=1;
    assert(report_request(&s,in,84,out,10,wall)==65 && !out[0]);
    assert(out[31]==3 && out[32]==107 && out[40]==2 && !out[56]);
    in[81]=121;
    expect(84,10,4);
    in[1]=7;
    in[81]=2;
    assert(report_request(&s,in,82,out,10,wall)==81 && out[16]==1 && out[24]==PAY);
    in[81]=6;
    expect(82,10,1);
    in[34]^=1;
    expect(82,10,2);
    expect(81,10,4);
    first();
    in[2]^=1;
    expect(85,11,2);
    first();
    in[34]^=1;
    expect(85,12,2);
    first();
    expect(84,13,4);
    expect(86,13,4);
    expect(102,13,4);
    expect(INPUT+1,13,4);
    in[66]=128;
    expect(85,13,4);
    first();
    expect(85,14,0);
    assert(out[1]==3 && out[2]==1);
    memcpy(in+85,out+3,16);
    /* Directory reads share authentication and do not consume the report cursor. */
    in[1]=3;
    in[73]=0;
    assert(report_request(&s,in,74,out,14,wall)==211 && !out[0] && out[8]==1);
    in[34]^=1;
    expect(74,14,2);
    in[34]^=1;
    in[1]=4;
    in[73]=1;
    assert(report_request(&s,in,82,out,14,wall)==21 && !out[0] && out[8]==1);
    in[1]=5;
    in[82]=1;
    expect(101,15,4);
    in[82]=3;
    expect(101,16,0);
    expect(101,17,4);
    first();
    expect(85,18,0);
    memcpy(in+85,out+3,16);
    expect(101,78,4);
    first();
    expect(85,3600,0);
    memcpy(in+85,out+3,16);
    expect(101,7200,2);
    login(pw,7210);
    first();
    in[1]=6;
    expect(85,7211,0);
    assert(out[1]==3 && out[2]==1);
    unsigned char previous[16];
    memcpy(previous,out+3,16);
    login(pw,7212);
    first();
    in[1]=6;
    memcpy(in+85,previous,16);
    expect(101,7213,4);
    expect(85,7214,0);
    memcpy(in+85,out+3,16);
    sqlite3 *w=NULL;
    assert(!sqlite3_open("usage.db",&w));
    assert(!sqlite3_exec(w,"UPDATE usage_daily SET up=up+1 WHERE device IN (0,1)",NULL,NULL,NULL));
    expect(101,7215,5);
    assert(!sqlite3_exec(w,"UPDATE usage_daily SET up=up-1 WHERE device IN (0,1)",NULL,NULL,NULL));
    assert(!sqlite3_close(w));
    first();
    expect(85,7216,0);
    expect(85,7215,2);
    expect(85,7217,2);
    assert(!sqlite3_close(s.billing) && !sqlite3_close(s.ledger));
    close(dir);
    puts("PASS report sessions, CSRF, framing, rotating cursor, expiry, stale ledger and clock rollback");
}
