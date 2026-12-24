#define _GNU_SOURCE
/* Wi-Fi networks of the customer interface and, by requests of their own, the
 * personal ones of the owner. No others. guard.c keeps the way back. */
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
typedef struct { Network network; bool home; int count,index; } Wanted;
#define OWN "kahaf_home"

static int networks(Network out[ZONES],bool home)
{
    char zone[ZONES][64],text[2048],value[64];
    int zonesFound=home ? homes(zone) : zones(zone),n=0;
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

int wifi_radios(char out[ZONES][64],bool shared[ZONES])
{
    Network list[ZONES];
    char text[2048],section[64],device[64],zone[ZONES][64];
    int n=0,rest[ZONES]={0};
    if (!zones(zone) && !homes(zone)) return 0;
    for (int i=0;n<ZONES && i<SECTIONS && show("wireless","wifi-device",i,text,sizeof text,section);i++)
        strcpy(out[n++],section);
    if (!shared) return n;
    int count=networks(list,false);
    for (int i=0;i<count;i++) for (int r=0;r<n;r++) rest[r]-=!strcmp(list[i].radio,out[r]);
    for (int i=0;i<SECTIONS && show("wireless","wifi-iface",i,text,sizeof text,section);i++)
        if (option(text,"wireless",section,"device",device,sizeof device))
            for (int r=0;r<n;r++) rest[r]+=!strcmp(device,out[r]);
    explicit_bzero(text,sizeof text);
    for (int r=0;r<n;r++) shared[r]=rest[r]>0;
    return n;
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
    if (networks(list,want->home)!=want->count) return false;
    const Network *b=&list[want->index];
    return !strcmp(a->name,b->name) && a->enabled==b->enabled && a->isolated==b->isolated &&
        !strcmp(a->encryption,b->encryption);
}

static const char *const modes[]={"none","sae-mixed","sae"};

/* The first radio of a band that has no personal network by our name yet. */
static bool vacant(int band,char radio[64])
{
    char text[2048],value[64],key[64];
    snprintf(key,sizeof key,"wireless." OWN "%d",band);
    get(key,value);
    if (value[0]) return false;
    for (int i=0;i<SECTIONS && show("wireless","wifi-device",i,text,sizeof text,radio);i++)
        if (option(text,"wireless",radio,"band",value,sizeof value) && value[0]=='0'+band && !strcmp(value+1,"g")) return true;
    return false;
}

static enum WifiResult add(const unsigned char *in)
{
    Network list[ZONES];
    Wanted want={.home=true};
    Network *w=&want.network;
    char zone[ZONES][64],script[1024];
    unsigned char now[8];
    size_t nameSize=in[12],keySize=in[45];
    if ((in[1]!=2 && in[1]!=5) || in[10]>(WIFI_ON|WIFI_ISOLATE) || (in[11]!=WIFI_MIXED && in[11]!=WIFI_WPA3) || !nameSize ||
        nameSize>32 || keySize>63 || (keySize && keySize<8) || !plain(in+13,nameSize,false) || !plain(in+46,keySize,true))
        return WIFI_REFUSED;
    if (!keySize) return WIFI_NEEDS_KEY;
    if (guard_busy(GUARD_WIRELESS)) return WIFI_WAITING;
    if (!guard_revision(GUARD_WIRELESS,now) || memcmp(now,in+2,8)) return WIFI_STALE;
    want.index=networks(list,true);
    want.count=want.index+1;
    if (!homes(zone) || want.count>ZONES || !vacant(in[1],w->radio)) return WIFI_REFUSED;
    memcpy(w->name,in+13,nameSize);
    w->enabled=in[10]&WIFI_ON;
    w->isolated=in[10]&WIFI_ISOLATE;
    strcpy(w->encryption,modes[in[11]]);
    snprintf(w->section,sizeof w->section,"wireless." OWN "%d",in[1]);
    const char *s=w->section;
    int n=snprintf(script,sizeof script,"set %s=wifi-iface\nset %s.device='%s'\nset %s.mode='ap'\nset %s.network='%s'\n"
        "set %s.ssid='%s'\nset %s.encryption='%s'\nset %s.key='%.*s'\nset %s.isolate='%d'\nset %s.disabled='%d'\ncommit wireless\n",
        s,s,w->radio,s,s,zone[0],s,w->name,s,w->encryption,s,(int)keySize,in+46,s,w->isolated,s,!w->enabled);
    bool ok=n>0 && (size_t)n<sizeof script && guard_change(GUARD_WIRELESS,script,applied,&want);
    explicit_bzero(script,sizeof script);
    return ok ? WIFI_OK : WIFI_FAILED;
}

static enum WifiResult change(const unsigned char *in,bool home)
{
    Network list[ZONES];
    unsigned char now[8];
    int count=networks(list,home),i=in[1];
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
    if (home && open) return in[11]==WIFI_OPEN ? WIFI_REFUSED : WIFI_NEEDS_KEY;
    if (open ? keySize : !keySize && !w->key) return open ? WIFI_REFUSED : WIFI_NEEDS_KEY;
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
    Wanted want={*w,home,count,i};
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
    bool ours=guard_pending(&left)==GUARD_WIRELESS,home=in[0]>=HOME_READ;
    if (in[0]==WIFI_SET || in[0]==HOME_SET) result=change(in,home);
    else if (in[0]==HOME_ADD) result=add(in);
    else if (in[0]==WIFI_KEEP) result=!ours ? WIFI_NOTHING : guard_keep() ? WIFI_OK : WIFI_FAILED;
    else if (in[0]==WIFI_UNDO) result=!ours ? WIFI_NOTHING : guard_undo() ? WIFI_OK : WIFI_FAILED;
    if (in[0]!=WIFI_READ && in[0]!=HOME_READ) fprintf(stderr,"kahaf-control: Wi-Fi request %u: result %d\n",in[0],result);
    int count=networks(list,home),i=in[1];
    out[1]=(unsigned char)result;
    out[2]=(unsigned char)count;
    out[3]=in[1];
    if (guard_pending(&left)==GUARD_WIRELESS) out[4]=(unsigned char)left;
    if (!guard_revision(GUARD_WIRELESS,out+5) && result==WIFI_OK) out[1]=WIFI_FAILED;
    char key[96],value[64],zone[ZONES][64];
    if (home && count<ZONES && homes(zone))
        out[15]=(unsigned char)((vacant(2,value) ? WIFI_ADD_2GHZ : 0)|(vacant(5,value) ? WIFI_ADD_5GHZ : 0));
    if (i>=count) return;
    snprintf(key,sizeof key,"wireless.%s.band",list[i].radio);
    get(key,value);
    out[13]=list[i].enabled;
    out[14]=security(list[i].encryption);
    out[16]=!strcmp(value,"2g") ? 2 : !strcmp(value,"5g") ? 5 : !strcmp(value,"6g") ? 6 : 0;
    snprintf(key,sizeof key,"wireless.%s.disabled",list[i].radio);
    get(key,value);
    out[15]|=(unsigned char)((list[i].key ? WIFI_HAS_KEY : 0)|(!strcmp(value,"1") ? WIFI_RADIO_OFF : 0)|
        (list[i].isolated ? WIFI_ISOLATED : 0));
    out[17]=(unsigned char)strlen(list[i].name);
    memcpy(out+18,list[i].name,out[17]);
}
