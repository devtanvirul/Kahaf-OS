#define _GNU_SOURCE
/* Wi-Fi networks of the customer interface, and no others. guard.c keeps the
 * way back. */
#include "wifi.h"
#include "control.h"
#include "guard.h"
#include "lookup.h"
#include "tool.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    char section[64],radio[64],name[33],encryption[32];
    bool enabled,key,isolated;
} Network;
typedef struct { Network network; int count,index; } Wanted;

static int networks(Network out[ZONES])
{
    char zone[ZONES][64],text[2048],value[64];
    int zonesFound=zones(zone),n=0;
    for (int i=0;zonesFound && i<SECTIONS && n<ZONES;i++) {
        Network *w=&out[n];
        memset(w,0,sizeof *w);
        if (!show("wireless","wifi-iface",i,text,sizeof text,w->section)) break;
        bool ours=false;
        /* A Wi-Fi that also belongs to another interface is not ours. */
        if (option(text,"wireless",w->section,"network",value,sizeof value))
            for (int z=0;z<zonesFound;z++) ours|=!strcmp(value,zone[z]);
        if (!ours || !option(text,"wireless",w->section,"mode",value,sizeof value) || strcmp(value,"ap") ||
            !option(text,"wireless",w->section,"device",w->radio,sizeof w->radio) || !word(w->radio) ||
            !option(text,"wireless",w->section,"ssid",w->name,sizeof w->name)) continue;
        if (!option(text,"wireless",w->section,"encryption",w->encryption,sizeof w->encryption))
            strcpy(w->encryption,"none");
        w->key=option(text,"wireless",w->section,"key",value,sizeof value) && strlen(value)>=8;
        w->enabled=!option(text,"wireless",w->section,"disabled",value,sizeof value) || !strcmp(value,"0");
        w->isolated=option(text,"wireless",w->section,"isolate",value,sizeof value) && !strcmp(value,"1");
        n++;
    }
    explicit_bzero(text,sizeof text);
    explicit_bzero(value,sizeof value);
    return n;
}

int wifi_radios(char out[ZONES][64])
{
    Network list[ZONES];
    int count=networks(list),n=0;
    for (int i=0;i<count;i++) {
        bool known=false;
        for (int r=0;r<n;r++) known|=!strcmp(out[r],list[i].radio);
        if (!known) strcpy(out[n++],list[i].radio);
    }
    return n;
}

bool wifi_shared(const char *radio)
{
    Network list[ZONES];
    char text[2048],section[64],device[64];
    int count=networks(list),ours=0,all=0;
    for (int i=0;i<count;i++) ours+=!strcmp(list[i].radio,radio);
    for (int i=0;i<SECTIONS && show("wireless","wifi-iface",i,text,sizeof text,section);i++)
        all+=option(text,"wireless",section,"device",device,sizeof device) && !strcmp(device,radio);
    explicit_bzero(text,sizeof text);
    return all>ours;
}

static unsigned char security(const char *encryption)
{
    return !strcmp(encryption,"none") ? WIFI_OPEN : !strcmp(encryption,"sae-mixed") ? WIFI_MIXED :
        !strcmp(encryption,"sae") ? WIFI_WPA3 : WIFI_SAME;
}

/* The value goes between single quotes, so it must not hold one. */
static bool plain(const unsigned char *s,size_t n,bool ascii)
{
    for (size_t i=0;i<n;i++)
        if (s[i]<0x20 || s[i]==0x7f || s[i]=='\'' || (ascii && s[i]>0x7e)) return false;
    return true;
}

/* The name of an anonymous section follows its options, so compare by position. */
static bool applied(const void *wanted)
{
    const Wanted *want=wanted;
    const Network *a=&want->network;
    Network list[ZONES];
    if (networks(list)!=want->count) return false;
    const Network *b=&list[want->index];
    return !strcmp(a->name,b->name) && a->enabled==b->enabled && a->isolated==b->isolated &&
        !strcmp(a->encryption,b->encryption);
}

static enum WifiResult change(const unsigned char *in)
{
    Network list[ZONES];
    unsigned char now[8];
    int count=networks(list),i=in[1];
    size_t nameSize=in[12],keySize=in[45];
    const unsigned char *name=in+13,*key=in+46;
    if (i>=count) return WIFI_STALE;
    bool on=in[10]&WIFI_ON,isolate=in[10]&WIFI_ISOLATE;
    if (in[10]>(WIFI_ON|WIFI_ISOLATE) || (in[11]>WIFI_WPA3 && in[11]!=WIFI_SAME) || !nameSize || nameSize>32 || keySize>63 ||
        (keySize && keySize<8) || !plain(name,nameSize,false) || !plain(key,keySize,true)) return WIFI_REFUSED;
    if (guard_busy(GUARD_WIRELESS)) return WIFI_WAITING;
    if (!guard_revision(GUARD_WIRELESS,now) || memcmp(now,in+2,8)) return WIFI_STALE;
    const Network *w=&list[i];
    bool open=in[11]==WIFI_OPEN || (in[11]==WIFI_SAME && security(w->encryption)==WIFI_OPEN);
    if (open ? keySize : !keySize && !w->key) return open ? WIFI_REFUSED : WIFI_NEEDS_KEY;
    static const char *const modes[]={"none","sae-mixed","sae"};
    char script[1024];
    int n=snprintf(script,sizeof script,"set wireless.%s.ssid='%.*s'\nset wireless.%s.disabled='%d'\n",
        w->section,(int)nameSize,name,w->section,!on);
    if (isolate!=w->isolated)
        n+=snprintf(script+n,sizeof script-(size_t)n,"set wireless.%s.isolate='%d'\n",w->section,isolate);
    if (in[11]!=WIFI_SAME)
        n+=snprintf(script+n,sizeof script-(size_t)n,"set wireless.%s.encryption='%s'\n",w->section,modes[in[11]]);
    if (keySize)
        n+=snprintf(script+n,sizeof script-(size_t)n,"set wireless.%s.key='%.*s'\n",w->section,(int)keySize,key);
    snprintf(script+n,sizeof script-(size_t)n,"commit wireless\n");
    Wanted want={*w,count,i};
    memcpy(want.network.name,name,nameSize);
    want.network.name[nameSize]=0;
    want.network.enabled=on;
    want.network.isolated=isolate;
    if (in[11]!=WIFI_SAME) strcpy(want.network.encryption,modes[in[11]]);
    bool ok=guard_change(GUARD_WIRELESS,script,applied,&want);
    explicit_bzero(script,sizeof script);
    return ok ? WIFI_OK : WIFI_FAILED;
}

void wifi_request(const unsigned char *in,unsigned char *out)
{
    Network list[ZONES];
    enum WifiResult result=WIFI_OK;
    int left;
    bool ours=guard_pending(&left)==GUARD_WIRELESS;
    if (in[0]==WIFI_SET) result=change(in);
    else if (in[0]==WIFI_KEEP) result=!ours ? WIFI_NOTHING : guard_keep() ? WIFI_OK : WIFI_FAILED;
    else if (in[0]==WIFI_UNDO) result=!ours ? WIFI_NOTHING : guard_undo() ? WIFI_OK : WIFI_FAILED;
    if (in[0]!=WIFI_READ) fprintf(stderr,"kahaf-control: Wi-Fi request %u: result %d\n",in[0],result);
    int count=networks(list),i=in[1];
    out[1]=(unsigned char)result;
    out[2]=(unsigned char)count;
    out[3]=in[1];
    if (guard_pending(&left)==GUARD_WIRELESS) out[4]=(unsigned char)left;
    if (!guard_revision(GUARD_WIRELESS,out+5) && result==WIFI_OK) out[1]=WIFI_FAILED;
    if (i>=count) return;
    char key[96],value[64];
    snprintf(key,sizeof key,"wireless.%s.band",list[i].radio);
    get(key,value);
    out[13]=list[i].enabled;
    out[14]=security(list[i].encryption);
    out[16]=!strcmp(value,"2g") ? 2 : !strcmp(value,"5g") ? 5 : !strcmp(value,"6g") ? 6 : 0;
    snprintf(key,sizeof key,"wireless.%s.disabled",list[i].radio);
    get(key,value);
    out[15]=(unsigned char)((list[i].key ? WIFI_HAS_KEY : 0)|(!strcmp(value,"1") ? WIFI_RADIO_OFF : 0)|
        (list[i].isolated ? WIFI_ISOLATED : 0));
    out[17]=(unsigned char)strlen(list[i].name);
    memcpy(out+18,list[i].name,out[17]);
}
