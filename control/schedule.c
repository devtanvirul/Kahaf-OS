#define _GNU_SOURCE
/* Restart at a fixed time in Dhaka, daily or once a week. The time counts only
 * after a time service has set the clock. A router that started less than an
 * hour ago is left alone, so a wrong clock cannot cause a restart loop. */
#include "schedule.h"
#include "control.h"
#include "guard.h"
#include "tool.h"
#include "../policy/clock_rule.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifndef REBOOT_TOOL
#define REBOOT_TOOL "/sbin/reboot"
#endif
#define OPTION "kahaf.main.reboot"
enum { MINUTE=60, DAY=86400, DHAKA=6*3600, LATE=5*MINUTE, REST=3600, LOOK=15*MINUTE };

typedef struct { unsigned char mode,day,hour,minute; } Plan;
static bool asked;
static Plan plan;
static time_t resting; /* No second try right after a failed restart. */

static time_t uptime(void)
{
    struct timespec now;
    clock_gettime(CLOCK_BOOTTIME,&now);
    return now.tv_sec;
}

/* Seconds in Dhaka, or -1 while the clock is not set. */
static time_t dhaka(void)
{
#ifdef SCHEDULE_CLOCK
    /* Test builds only. The package never defines this path. */
    long long now=-1;
    FILE *file=fopen(SCHEDULE_CLOCK,"r");
    if (!file) return -1;
    if (fscanf(file,"%lld",&now)!=1) now=-1;
    fclose(file);
    return now<0 ? -1 : (time_t)now+DHAKA;
#else
    struct timex t={.modes=0};
    if (adjtimex(&t)<0 || !clock_rule(t.status)) return -1;
    return time(NULL)+DHAKA;
#endif
}

/* "daily 04:30" or "5 04:30" with Sunday as 0. Anything else is off. */
static Plan parse(const char *s)
{
    Plan p={0},off={0};
    if (!strncmp(s,"daily ",6)) { p.mode=SCHEDULE_DAILY; s+=6; }
    else if (s[0]>='0' && s[0]<='6' && s[1]==' ') { p.mode=SCHEDULE_WEEKLY; p.day=(unsigned char)(s[0]-'0'); s+=2; }
    else return off;
    if (strlen(s)!=5 || s[2]!=':' || strspn(s,"0123456789")!=2 || strspn(s+3,"0123456789")!=2) return off;
    p.hour=(unsigned char)((s[0]-'0')*10+s[1]-'0');
    p.minute=(unsigned char)((s[3]-'0')*10+s[4]-'0');
    return p.hour<24 && p.minute<60 ? p : off;
}

static void load(void)
{
    char value[64];
    get(OPTION,value);
    plan=parse(value);
}

/* Seconds since the last planned time, or -1 when there is none. */
static time_t since(time_t now)
{
    time_t start=(time_t)plan.hour*3600+plan.minute*MINUTE,period=DAY;
    if (plan.mode==SCHEDULE_OFF || now<0) return -1;
    if (plan.mode==SCHEDULE_WEEKLY) {
        start+=(time_t)((plan.day+3)%7)*DAY; /* The epoch was a Thursday. */
        period*=7;
    }
    return ((now-start)%period+period)%period;
}

void schedule_tick(void)
{
    load(); /* It can also be edited in the file. */
    time_t past=since(dhaka()),up=uptime();
    int left;
    /* A network change that waits for its answer goes back in minutes. */
    if (guard_pending(&left)>=0 || (!asked && (past<0 || past>=LATE || up<REST)) || up<resting) return;
    fprintf(stderr,"kahaf-control: %s restart\n",asked ? "requested" : "planned");
    asked=false;
    resting=up+LATE;
    char *const args[]={REBOOT_TOOL,NULL};
    if (!run(args,NULL,NULL,0)) fprintf(stderr,"kahaf-control: restart failed\n");
}

int schedule_wait(void)
{
    int left;
    if (asked) return guard_pending(&left)>=0 ? -1 : 0;
    time_t past=since(dhaka()),period=plan.mode==SCHEDULE_WEEKLY ? 7*DAY : DAY;
    /* Look again now and then: the clock can be set or jump. */
    if (plan.mode==SCHEDULE_OFF) return LOOK*1000;
    if (past<0) return MINUTE*1000;
    if (past<LATE) return MINUTE*1000;
    return (int)(period-past<LOOK ? period-past : LOOK)*1000;
}

static enum ControlResult change(const unsigned char *in)
{
    char value[64],script[128],changes[64];
    const Plan want={in[1],in[2],in[3],in[4]};
    if (want.mode>SCHEDULE_WEEKLY || want.day>6 || want.hour>23 || want.minute>59) return CONTROL_REFUSED;
    load();
    if (memcmp(&plan,in+5,sizeof plan)) return CONTROL_STALE;
    char *const pending[]={UCI,"-q","changes","kahaf",NULL};
    /* A commit would also save changes that somebody else has prepared. */
    if (!run(pending,NULL,changes,sizeof changes) || changes[0]) return CONTROL_WAITING;
    if (want.mode==SCHEDULE_OFF) strcpy(value,"off");
    else {
        char day[2]={(char)('0'+want.day),0};
        snprintf(value,sizeof value,"%s %02u:%02u",want.mode==SCHEDULE_DAILY ? "daily" : day,want.hour,want.minute);
    }
    snprintf(script,sizeof script,OPTION "=%s",value);
    char *const set[]={UCI,"-q","set",script,NULL},*const commit[]={UCI,"-q","commit","kahaf",NULL};
    char *const undo[]={UCI,"-q","revert","kahaf",NULL};
    char saved[64];
    if (!run(set,NULL,NULL,0) || !run(commit,NULL,NULL,0)) {
        run(undo,NULL,NULL,0);
        load();
        return CONTROL_FAILED;
    }
    get(OPTION,saved);
    load();
    return strcmp(saved,value) ? CONTROL_FAILED : CONTROL_OK;
}

void schedule_request(const unsigned char *in,unsigned char *out)
{
    int left;
    enum ControlResult result=CONTROL_OK;
    if (in[0]==SCHEDULE_SET) result=change(in);
    else if (in[0]==SCHEDULE_NOW) {
        if (guard_pending(&left)>=0) result=CONTROL_WAITING;
        else asked=true;
    }
    if (in[0]!=SCHEDULE_READ) fprintf(stderr,"kahaf-control: restart request %u: result %d\n",in[0],result);
    load();
    out[1]=(unsigned char)result;
    out[2]=plan.mode;
    out[3]=plan.day;
    out[4]=plan.hour;
    out[5]=plan.minute;
    out[6]=dhaka()>=0;
}
