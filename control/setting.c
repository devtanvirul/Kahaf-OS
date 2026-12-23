#define _GNU_SOURCE
#include "setting.h"
#include "tool.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef INIT_DIR
#define INIT_DIR "/etc/init.d"
#endif
#ifndef TC_TOOL
#define TC_TOOL "/sbin/tc"
#endif
#define KEEP "traffic_keep"

enum ControlResult setting_save(const char *option,const char *value)
{
    char key[64],script[160],now[64];
    char *const changes[]={UCI,"-q","changes","kahaf",NULL};
    /* A commit would also save changes that somebody else has prepared. */
    if (!run(changes,NULL,now,sizeof now) || now[0]) return CONTROL_WAITING;
    snprintf(key,sizeof key,"kahaf.main.%s",option);
    snprintf(script,sizeof script,"%s=%s",key,value);
    char *const set[]={UCI,"-q","set",script,NULL},*const commit[]={UCI,"-q","commit","kahaf",NULL};
    char *const undo[]={UCI,"-q","revert","kahaf",NULL};
    if (!run(set,NULL,NULL,0) || !run(commit,NULL,NULL,0)) {
        run(undo,NULL,NULL,0);
        return CONTROL_FAILED;
    }
    get(key,now);
    return strcmp(now,value) ? CONTROL_FAILED : CONTROL_OK;
}

/* The same rule as in traffic/main.c. Anything else keeps everything. */
static unsigned char months(void)
{
    char value[64];
    get("kahaf.main." KEEP,value);
    size_t n=strlen(value);
    int v=n && n<4 && strspn(value,"0123456789")==n ? atoi(value) : 0;
    return v<3 || v>120 ? 0 : (unsigned char)v;
}

void keep_request(const unsigned char *in,unsigned char *out)
{
    enum ControlResult result=CONTROL_OK;
    if (in[0]==KEEP_SET) {
        char value[8];
        char *const reload[]={INIT_DIR "/kahaf-traffic","reload",NULL};
        snprintf(value,sizeof value,"%u",in[1]);
        if (in[1] && (in[1]<3 || in[1]>120)) result=CONTROL_REFUSED;
        else if (in[2]!=months()) result=CONTROL_STALE;
        else if (!(result=setting_save(KEEP,value)) && !run(reload,NULL,NULL,0)) result=CONTROL_FAILED;
        fprintf(stderr,"kahaf-control: keep %u months of usage: result %d\n",in[1],result);
    }
    out[1]=(unsigned char)result;
    out[2]=months();
}

/* The same rule as in the init scripts. Anything else is Kahaf mode. */
static bool plain(void)
{
    char value[64];
    get("kahaf.main.mode",value);
    return !strcmp(value,"openwrt");
}

void mode_request(const unsigned char *in,unsigned char *out)
{
    enum ControlResult result=CONTROL_OK;
    if (in[0]==MODE_SET) {
        char *const policy[]={INIT_DIR "/kahaf-policy","reload",NULL},*const portal[]={INIT_DIR "/kahaf-portal","reload",NULL};
        if (in[1]>1 || in[2]>1) result=CONTROL_REFUSED;
        else if (in[2]!=plain()) result=CONTROL_STALE;
        else if (!(result=setting_save("mode",in[1] ? "openwrt" : "kahaf"))) {
            /* Both, also when the first one fails. */
            bool first=run(policy,NULL,NULL,0),second=run(portal,NULL,NULL,0);
            if (!first || !second) result=CONTROL_FAILED;
        }
        fprintf(stderr,"kahaf-control: %s mode: result %d\n",in[1] ? "plain OpenWrt" : "Kahaf",result);
    }
    out[1]=(unsigned char)result;
    out[2]=plain();
}

/* The same rule as in kahaf-policy.init. Anything else is off. */
static void line(int out[2])
{
    char value[64],back[32];
    get("kahaf.main.line",value);
    if (sscanf(value,"%4d %4d",out,out+1)!=2 || out[0]<0 || out[1]<0) { out[0]=out[1]=0; return; }
    snprintf(back,sizeof back,"%d %d",out[0],out[1]);
    if (strcmp(back,value)) out[0]=out[1]=0;
}

void line_request(const unsigned char *in,unsigned char *out)
{
    enum ControlResult result=CONTROL_OK;
    int now[2],to[]={in[1]<<8|in[2],in[3]<<8|in[4]},seen[]={in[5]<<8|in[6],in[7]<<8|in[8]};
    line(now);
    if (in[0]==LINE_SET) {
        char value[32];
        char *const reload[]={INIT_DIR "/kahaf-policy","reload",NULL};
        snprintf(value,sizeof value,"%d %d",to[0],to[1]);
        if (to[0]>LINE_LIMIT || to[1]>LINE_LIMIT) result=CONTROL_REFUSED;
        else if (seen[0]!=now[0] || seen[1]!=now[1]) result=CONTROL_STALE;
        else if ((to[0] || to[1]) && access(TC_TOOL,X_OK)) result=CONTROL_NOT_READY;
        else if (!(result=setting_save("line",value)) && !run(reload,NULL,NULL,0)) result=CONTROL_FAILED;
        fprintf(stderr,"kahaf-control: customers share %s: result %d\n",value,result);
        line(now);
    }
    out[1]=(unsigned char)result;
    for (int i=0;i<2;i++) {
        out[2+2*i]=(unsigned char)(now[i]>>8);
        out[3+2*i]=(unsigned char)now[i];
    }
    out[6]=!access(TC_TOOL,X_OK);
}
