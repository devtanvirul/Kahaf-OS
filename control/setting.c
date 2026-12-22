#define _GNU_SOURCE
#include "setting.h"
#include "tool.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef INIT_DIR
#define INIT_DIR "/etc/init.d"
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
