#define _GNU_SOURCE
/* Real records and the real decision, with a simulated clock and kernel. */
#include "../../enforce/decide.h"
#include "../../backend/registry.h"
#include "../../policy/clock.h"
#include "../../policy/rates.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int64_t wall,boot=1000;
static bool synced=true,offloaded;
static enum GateResult set_result,check_result;
static int sets,checks;
static uint32_t sharing=1;
static uint64_t mask; /* devices that may pass now */
static Pass first; /* the row of device 1 */
static uint64_t reminded; /* devices that get the reminder */
static uint64_t ended; /* devices that only reach what stays open */

static enum GateResult set(void *c,const Pass *rows,size_t n,bool *offload,uint32_t *share)
{
    (void)c;
    sets++;
    if (set_result) return set_result;
    mask=reminded=ended=0;
    for (size_t i=0;i<n;i++) {
        if (rows[i].late) { ended|=1ULL<<rows[i].key; continue; }
        assert(!ended); /* they come last */
        mask|=1ULL<<rows[i].key;
        if (rows[i].key==1) first=rows[i];
        if (rows[i].grace) reminded|=1ULL<<rows[i].key;
    }
    *offload=offloaded;
    *share=sharing;
    check_result=GATE_OK;
    return GATE_OK;
}
static enum GateResult check(void *c,bool *offload,uint32_t *share) 
{
    (void)c;
    checks++;
    *offload=offloaded;
    *share=sharing;
    return check_result;
}
static bool now(void *c,int64_t *w,int64_t *b,bool *s) { (void)c; *w=wall; *b=boot; *s=synced; return true; }

static int64_t utc(int day,int h,int m,int s)
{
    struct tm t={.tm_year=day/10000-1900,.tm_mon=day/100%100-1,.tm_mday=day%100,.tm_hour=h,.tm_min=m,.tm_sec=s};
    return timegm(&t)-21600; /* a Dhaka date and time */
}

static Decider d;
static void step(void) { boot+=2; decide_step(&d); }

static sqlite3 *db;
static void enroll(int owner,int day,Plan plan)
{
    char mac[13];
    snprintf(mac,sizeof mac,"02AB0000%04X",(unsigned)owner);
    ChangeSet c={.change=ENROLL,.customer=owner,.request=1,.day=day,.name="Lab",.phone="0",.cap=2,.plan=plan};
    assert(!registry_change(db,&c));
    c.change=ATTACH; c.expected=1; c.request=2; c.device=owner; c.mac=mac;
    assert(!registry_change(db,&c));
}
static void policy(int owner,int day,bool blocked)
{
    Entry e;
    assert(!store_latest(db,(uint64_t)owner,&e));
    assert(!store_policy(db,(uint64_t)owner,e.account.revision,e.account.last_request+1,day,blocked,false));
}
static void expect(uint32_t mode,uint64_t devices,uint32_t denied)
{
    if (d.state.mode!=mode || mask!=devices || d.state.denied!=denied) {
        fprintf(stderr,"mode %u devices %llx denied %u\n",d.state.mode,(unsigned long long)mask,d.state.denied);
        abort();
    }
}
enum { PAID=1<<1, GRACE_=1<<2, OVER=1<<3, FREE_=1<<4, STOP=1<<5, FOREVER=1<<6 };

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    umask(0077);
    d.version=-1;
    d.probe=(GateProbe){NULL,set,check,now};
    wall=utc(20270110,12,0,0);
    /* No records yet: nothing is installed and nothing is claimed. */
    step();
    assert(d.state.mode==ACCESS_STORAGE && !d.state.installed && !sets);
    assert(!store_open("billing.db",true,&db) && !registry_upgrade(db) && !rates_init(db));
    step();
    expect(ACCESS_ACTIVE,0,0); /* no registered device: nobody may pass */
    enroll(1,20270101,(Plan){20270131,31,5,500,0,false,false});
    enroll(2,20270101,(Plan){20270108,8,5,500,0,false,false});
    enroll(3,20270101,(Plan){20270104,4,5,500,0,false,false});
    enroll(4,20270101,(Plan){20270104,4,5,0,0,false,false});
    enroll(5,20270101,(Plan){20270131,31,5,500,0,true,false});
    enroll(6,20270101,(Plan){20270104,4,-1,500,0,false,false});
    step();
    expect(ACCESS_ACTIVE,PAID|GRACE_|FREE_|FOREVER,2);
    assert(d.state.installed && d.state.allowed==4 && d.state.day==20270110);
    assert(reminded==(GRACE_|FOREVER)); /* until they pay, also without an end */
    int before=sets;
    step(); step();
    assert(sets==before && checks>=2); /* only checks when nothing changed */
    puts("PASS active, grace, free and unlimited grace pass. Blocked and expired do not");

    /* A changed limit or priority is applied at once. */
    Profile p;
    assert(first.group==1 && !first.down && !first.up && !registry_profile(db,1,&p));
    assert(!rates_append(db,1,p.version,&(Rates){0,20270110,20,5,0}));
    before=sets; step();
    assert(sets==before+1 && first.down==20 && first.up==5);
    assert(!rates_append(db,1,p.version,&(Rates){1,20270110,20,5,2}));
    assert(first.priority==0 && d.state.share==1);
    sharing=3; step(); assert(sets==before+2 && first.priority==2 && d.state.share==3);
    sharing=1; step(); assert(sets==before+2 && d.state.share==1);
    expect(ACCESS_ACTIVE,PAID|GRACE_|FREE_|FOREVER,2);
    puts("PASS saved speed limits and priorities reach the rules");

    /* What stays open after the end is for plans that ended, not for a block. */
    assert(!ended && !d.late);
    d.keep=true;
    step(); expect(ACCESS_ACTIVE,PAID|GRACE_|FREE_|FOREVER,2);
    assert(ended==OVER && d.late==1 && d.state.allowed==4);
    before=sets; step(); assert(sets==before);
    d.keep=false;
    step(); expect(ACCESS_ACTIVE,PAID|GRACE_|FREE_|FOREVER,2);
    assert(!ended && !d.late && sets==before+1);
    puts("PASS only devices whose plan has ended reach what stays open");

    /* Grace ends after 13 January, at Dhaka midnight. */
    wall=utc(20270113,23,59,59); step(); expect(ACCESS_ACTIVE,PAID|GRACE_|FREE_|FOREVER,2);
    wall=utc(20270114,0,0,0); step(); expect(ACCESS_ACTIVE,PAID|FREE_|FOREVER,3);
    Entry e;
    assert(!store_latest(db,2,&e));
    assert(!store_apply(db,2,e.account.revision,e.account.last_request+1,20270114,PAY,500,AUTO,&e));
    step(); expect(ACCESS_ACTIVE,PAID|GRACE_|FREE_|FOREVER,2);
    policy(4,20270114,true); step(); expect(ACCESS_ACTIVE,PAID|GRACE_|FOREVER,3);
    policy(5,20270114,false); step(); expect(ACCESS_ACTIVE,PAID|GRACE_|STOP|FOREVER,2);
    ChangeSet c={.change=DETACH,.customer=5,.expected=2,.request=3,.device=5,.day=20270114};
    assert(!registry_change(db,&c));
    step(); expect(ACCESS_ACTIVE,PAID|GRACE_|FOREVER,2);
    puts("PASS midnight, payment, block, unblock and removal");

    /* A reboot without time: neither 1970 nor a far date cuts a paid plan. */
    synced=false;
    const int64_t wrong[]={0,1000000000,utc(20270601,0,0,0),utc(20900101,0,0,0)};
    for (size_t i=0;i<sizeof wrong/sizeof *wrong;i++) {
        wall=wrong[i]; step(); expect(ACCESS_CLOCK,PAID|GRACE_|FOREVER,2);
        assert(d.state.day==20270114 && d.state.installed);
        assert(!reminded); /* no reminder and no count of days by a wrong clock */
    }
    policy(1,20270114,true); step(); expect(ACCESS_CLOCK,GRACE_|FOREVER,3); /* blocks still apply */
    policy(1,20270114,false); step(); expect(ACCESS_CLOCK,PAID|GRACE_|FOREVER,2);
    synced=true;
    wall=utc(20270114,1,0,0); step(); expect(ACCESS_ACTIVE,PAID|GRACE_|FOREVER,2);
    /* One record with a wrong future date cuts neither this nor other customers. */
    policy(1,20280101,true); step(); expect(ACCESS_CLOCK,GRACE_|FOREVER,3);
    assert(d.state.day==20270114);
    enroll(7,20280101,(Plan){20280131,31,5,500,0,false,false});
    step(); expect(ACCESS_CLOCK,GRACE_|FOREVER|1<<7,3);
    wall=utc(20280101,1,0,0); step(); assert(d.state.mode==ACCESS_ACTIVE);
    wall=utc(20270114,1,0,0); step();
    puts("PASS unset clock and wrong dates keep paid plans open and blocks closed");

    /* Failed reads keep the last rules. A lost table still returns. */
    uint64_t kept=mask;
    assert(!sqlite3_exec(db,"BEGIN EXCLUSIVE",NULL,NULL,NULL));
    step(); expect(ACCESS_CLOCK,kept,3); /* a short lock is not a failure */
    boot+=20; step(); expect(ACCESS_STORAGE,kept,3); assert(d.state.installed);
    mask=0; check_result=GATE_LOST; step(); expect(ACCESS_STORAGE,kept,3); assert(d.state.installed);
    assert(!sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL));
    step(); expect(ACCESS_CLOCK,kept,3);
    assert(!rename("billing.db","away"));
    boot+=20; step(); expect(ACCESS_STORAGE,kept,3);
    /* Another file under the same name takes effect at once. */
    sqlite3 *old=db;
    assert(!store_open("billing.db",true,&db) && !registry_upgrade(db) && !rates_init(db));
    enroll(9,20270101,(Plan){20270131,31,5,500,0,false,false});
    step(); expect(ACCESS_ACTIVE,1<<9,0);
    sqlite3_close(db);
    assert(!rename("away","billing.db"));
    db=old;
    step(); expect(ACCESS_CLOCK,kept,3);
    FILE *f=fopen("other","w");
    assert(f && fputs("not a database",f)>0 && !fclose(f) && !rename("billing.db","away") && !rename("other","billing.db"));
    boot+=20; step(); expect(ACCESS_STORAGE,kept,3);
    assert(!rename("away","billing.db"));
    step(); expect(ACCESS_CLOCK,kept,3);
    puts("PASS busy, missing, foreign and restored records");

    wall=utc(20280101,1,0,0);
    offloaded=true; step(); assert(d.state.mode==ACCESS_OFFLOAD && d.state.installed);
    offloaded=false; step(); assert(d.state.mode==ACCESS_ACTIVE);
    before=sets;
    check_result=GATE_LOST; step(); assert(sets==before+1 && d.state.mode==ACCESS_ACTIVE);
    check_result=GATE_FAILED; step(); assert(d.state.mode==ACCESS_RULES && !d.state.installed);
    set_result=GATE_FAILED; step(); assert(d.state.mode==ACCESS_RULES && !d.state.installed);
    set_result=GATE_OK; step(); assert(d.state.mode==ACCESS_ACTIVE && d.state.installed);
    puts("PASS offload, lost table and failed rules are reported and repaired");

    AccessState s;
    access_state_read(".",&s);
    assert(s.mode==ACCESS_OFF);
    struct timespec up;
    assert(!clock_gettime(CLOCK_BOOTTIME,&up));
    d.state.beat=up.tv_sec;
    assert(access_state_write(".",&d.state));
    access_state_read(".",&s);
    assert(!memcmp(&s,&d.state,sizeof s));
    d.state.beat-=ACCESS_STALE+1;
    assert(access_state_write(".",&d.state));
    access_state_read(".",&s);
    assert(s.mode==ACCESS_SILENT && !s.installed && !s.allowed);
    access_state_clear(".");
    access_state_read(".",&s);
    assert(s.mode==ACCESS_OFF);
    decide_stop(&d);
    sqlite3_close(db);
    puts("PASS a silent service is never shown as active");
    return 0;
}
