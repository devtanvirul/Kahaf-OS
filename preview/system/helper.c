/* Plays the root helper (control/): same requests and answers, but it only
 * remembers what a router would write into its settings. */
#include "demo.h"
#include "control/control.h"
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <openssl/evp.h>

enum { ASKED=120000, FILES_WIFI=8, FILES_DHCP=4, FILES_NET=2, FILES_ALL=15 };
typedef struct { bool on,isolated,key; unsigned char band,security,length,name[32]; } Net;
static struct Saved {
    Net wifi[2],home[2];
    unsigned char radio[2][5]; /* channel, generation, width, power, flags */
    unsigned char dhcp[7];     /* on, first, number, minutes */
    unsigned char uplink[UPLINK_REPLY];
    bool guest,guest_key;
    unsigned char guest_length,guest_name[32];
} now={
    .wifi={{true,true,false,2,WIFI_OPEN,18,"Nilakash Broadband"},{true,true,false,5,WIFI_OPEN,21,"Nilakash Broadband 5G"}},
    .home={{true,false,true,2,WIFI_MIXED,12,"Nilakash-Own"},{true,false,true,5,WIFI_MIXED,12,"Nilakash-Own"}},
    .radio={{6,6,20,0,RADIO_SHARED},{149,6,80,0,RADIO_SHARED}},
    .dhcp={1,0,10,0,200,0x02,0xd0},
    .guest_length=14,.guest_name="Nilakash-Guest"
},before;
static int files;             /* what waits for an answer */
static int64_t until;
static unsigned char revision=1,options=7,months=12,plain_mode,reach_on,line[4],plan[4]={SCHEDULE_WEEKLY,5,4,0};
static struct { unsigned char phase,sum[32]; uint32_t size; } firmware;

bool helper_on(int option) { return options>>option&1; }
bool helper_plain(void) { return plain_mode; }

static void settle(bool undo)
{
    if (undo) now=before;
    if (undo) revision++;
    files=0;
}
static int left(int which)
{
    if (files && demo_now()>=until) settle(true);
    return files==which ? (int)((until-demo_now()+999)/1000) : 0;
}
static bool wait(int which)
{
    (void)left(0);
    if (files) return false;
    before=now;
    files=which;
    until=demo_now()+ASKED;
    revision++;
    return true;
}
/* The answer to a change: keep, undo, or what set did. */
static unsigned char answered(int which,bool keep)
{
    (void)left(0);
    if (files!=which) return WIFI_NOTHING;
    settle(!keep);
    return WIFI_OK;
}
static bool stale(const unsigned char *p) { return p[7]!=revision; }

static size_t wifi(const unsigned char *in,unsigned char *out)
{
    bool home=in[0]>=HOME_READ;
    Net *list=home ? now.home : now.wifi;
    unsigned char result=WIFI_OK;
    (void)left(0);
    if (in[0]==WIFI_KEEP || in[0]==WIFI_UNDO) result=answered(FILES_WIFI,in[0]==WIFI_KEEP);
    else if (in[0]==HOME_ADD) result=WIFI_REFUSED;
    else if (in[0]==WIFI_SET || in[0]==HOME_SET) {
        const unsigned char *b=in+10;
        Net *w=list+(in[1]&1);
        unsigned char security=b[1]==WIFI_SAME ? w->security : b[1];
        if (in[1]>1 || stale(in+2)) result=WIFI_STALE;
        else if (!b[2] || b[2]>32 || (home && security==WIFI_OPEN) || (security==WIFI_OPEN && b[35])) result=WIFI_REFUSED;
        else if (security!=WIFI_OPEN && !b[35] && !w->key) result=WIFI_NEEDS_KEY;
        else if (!wait(FILES_WIFI)) result=WIFI_WAITING;
        else {
            w->on=b[0]&WIFI_ON;
            w->isolated=b[0]&WIFI_ISOLATE;
            w->security=security;
            w->key=security!=WIFI_OPEN;
            w->length=b[2];
            memset(w->name,0,32);
            memcpy(w->name,b+3,b[2]);
        }
    }
    const Net *w=(home ? now.home : now.wifi)+(in[1]&1);
    out[1]=result;
    out[2]=2;
    out[3]=in[1];
    out[4]=(unsigned char)left(FILES_WIFI);
    out[12]=revision;
    if (in[1]>1) return WIFI_REPLY;
    out[13]=w->on;
    out[14]=w->security;
    out[15]=(unsigned char)((w->key ? WIFI_HAS_KEY : 0)|(w->isolated ? WIFI_ISOLATED : 0));
    out[16]=w->band;
    out[17]=w->length;
    memcpy(out+18,w->name,w->length);
    return WIFI_REPLY;
}

static size_t radio(const unsigned char *in,unsigned char *out)
{
    unsigned char result=WIFI_OK;
    (void)left(0);
    if (in[0]==RADIO_SET) {
        unsigned char *r=now.radio[in[1]&1];
        if (in[1]>1 || stale(in+2)) result=WIFI_STALE;
        else if (!wait(FILES_WIFI)) result=WIFI_WAITING;
        else for (int i=0;i<4;i++) if (in[10+i]!=RADIO_SAME) r[i]=in[10+i];
    }
    out[1]=result;
    out[2]=2;
    out[3]=in[1];
    out[4]=(unsigned char)left(FILES_WIFI);
    out[12]=revision;
    if (in[1]>1) return RADIO_REPLY;
    out[13]=in[1] ? 5 : 2;
    memcpy(out+14,now.radio[in[1]],5);
    memcpy(out+19,"BD",2);
    return RADIO_REPLY;
}

static size_t dhcp(const unsigned char *in,unsigned char *out)
{
    unsigned char result=WIFI_OK;
    (void)left(0);
    if (in[0]==DHCP_KEEP || in[0]==DHCP_UNDO) result=answered(FILES_DHCP,in[0]==DHCP_KEEP);
    else if (in[0]==DHCP_SET) {
        unsigned first=in[11]*256u+in[12],count=in[13]*256u+in[14];
        if (in[1] || stale(in+2)) result=WIFI_STALE;
        else if (!first || !count || first+count>254) result=WIFI_REFUSED;
        else if (!wait(FILES_DHCP)) result=WIFI_WAITING;
        else memcpy(now.dhcp,in+10,7);
    }
    out[1]=result;
    out[2]=1;
    out[3]=in[1];
    out[4]=(unsigned char)left(FILES_DHCP);
    out[12]=revision;
    memcpy(out+13,now.dhcp,7);
    memcpy(out+20,(unsigned char[]){10,66,0,1,24},5);
    return DHCP_REPLY;
}

static size_t uplink(const unsigned char *in,unsigned char *out)
{
    unsigned char result=WIFI_OK,*u=now.uplink;
    if (!u[2]) {
        const char user[]="nilakash-demo";
        const unsigned char own[]={0x02,0xCA,0x33,0,0,1};
        u[2]=UPLINK_PPPOE;
        u[29]=UPLINK_HAS_SECRET;
        u[34]=sizeof user-1;
        memcpy(u+35,user,sizeof user-1);
        memcpy(u+35+UPLINK_TEXT+6,own,6);
    }
    (void)left(0);
    if (in[0]==UPLINK_KEEP || in[0]==UPLINK_UNDO) result=answered(FILES_NET,in[0]==UPLINK_KEEP);
    else if (in[0]==UPLINK_SET) {
        const unsigned char *user=in+27,*secret=user+1+UPLINK_TEXT,*tail=secret+1+UPLINK_TEXT;
        if (stale(in+1)) result=WIFI_STALE;
        else if (!in[9] || in[9]>UPLINK_STATIC || user[0]>UPLINK_TEXT || (in[9]==UPLINK_PPPOE && !user[0])) result=WIFI_REFUSED;
        else if (in[9]==UPLINK_PPPOE && !secret[0] && !(u[29]&UPLINK_HAS_SECRET)) result=WIFI_NEEDS_KEY;
        else if (!wait(FILES_NET)) result=WIFI_WAITING;
        else {
            u[2]=in[9];
            memcpy(u+12,in+10,17);        /* address, prefix, gateway, DNS */
            u[29]=in[9]==UPLINK_PPPOE ? UPLINK_HAS_SECRET : 0;
            memcpy(u+34,user,1+UPLINK_TEXT);
            memcpy(u+35+UPLINK_TEXT,tail,6);
            memcpy(u+47+UPLINK_TEXT,tail+6,2);
        }
    }
    memcpy(out,now.uplink,UPLINK_REPLY);
    out[0]=0;
    out[1]=result;
    out[3]=(unsigned char)left(FILES_NET);
    out[11]=revision;
    out[29]|=UPLINK_KNOWN|UPLINK_UP;
    memcpy(out+30,(unsigned char[]){100,64,12,37},4);
    return UPLINK_REPLY;
}

static size_t guest(const unsigned char *in,unsigned char *out)
{
    unsigned char result=WIFI_OK;
    (void)left(0);
    if (in[0]==GUEST_KEEP || in[0]==GUEST_UNDO) result=answered(FILES_ALL,in[0]==GUEST_KEEP);
    else if (in[0]==GUEST_SET) {
        if (!in[10] || in[10]>32 || (in[43] && in[43]<8)) result=WIFI_REFUSED;
        else if (!in[43] && !now.guest_key) result=WIFI_NEEDS_KEY;
        else if (stale(in+1)) result=WIFI_STALE;
        else if (!wait(FILES_ALL)) result=WIFI_WAITING;
        else {
            now.guest=in[9];
            now.guest_key=true;
            now.guest_length=in[10];
            memset(now.guest_name,0,32);
            memcpy(now.guest_name,in+11,in[10]);
        }
    }
    out[1]=result;
    out[2]=(unsigned char)left(FILES_ALL);
    out[10]=revision;
    out[11]=(unsigned char)((now.guest ? GUEST_ON : 0)|(now.guest_key ? GUEST_HAS_KEY : 0));
    out[12]=GUEST_2GHZ|GUEST_5GHZ;
    if (now.guest_key) memcpy(out+13,(unsigned char[]){10,77,0,1},4);
    out[17]=now.guest_length;
    memcpy(out+18,now.guest_name,now.guest_length);
    return GUEST_REPLY;
}

static size_t image(const unsigned char *in,unsigned char *out)
{
    unsigned char result=CONTROL_OK;
    if (in[0]==FIRMWARE_CHECK) {
        static unsigned char part[65536];
        int fd=open(DEMO_RUN "/firmware.bin",O_RDONLY);
        EVP_MD_CTX *c=EVP_MD_CTX_new();
        firmware.size=0;
        EVP_DigestInit_ex(c,EVP_sha256(),NULL);
        for (ssize_t n;fd>=0 && (n=read(fd,part,sizeof part))>0;firmware.size+=(uint32_t)n) EVP_DigestUpdate(c,part,(size_t)n);
        EVP_DigestFinal_ex(c,firmware.sum,NULL);
        EVP_MD_CTX_free(c);
        if (fd>=0) close(fd);
        unlink(DEMO_RUN "/firmware.bin");
        firmware.phase=firmware.size ? FIRMWARE_READY : FIRMWARE_NONE;
        if (!firmware.size) result=CONTROL_FAILED;
    } else if (in[0]==FIRMWARE_WRITE) {
        if (files) result=CONTROL_WAITING;
        else if (firmware.phase!=FIRMWARE_READY || memcmp(in+1,firmware.sum,32)) result=CONTROL_STALE;
        else firmware.phase=FIRMWARE_WRITING;
    } else if (in[0]==FIRMWARE_DROP) memset(&firmware,0,sizeof firmware);
    out[1]=result;
    out[2]=firmware.phase;
    for (int i=0;i<4;i++) out[3+i]=(unsigned char)(firmware.size>>(24-8*i));
    memcpy(out+7,firmware.sum,32);
    return FIRMWARE_REPLY;
}

bool helper_written(void)
{
    bool yes=firmware.phase==FIRMWARE_WRITING;
    if (yes) memset(&firmware,0,sizeof firmware);
    return yes;
}

size_t helper_request(const unsigned char *in,size_t n,unsigned char *out,size_t size)
{
    memset(out,0,size<256 ? size : 256);
    if (n==1 && in[0]==CONTROL_READ) {
        out[2]=options;
        out[3]=7;
        return CONTROL_REPLY;
    }
    if (n==4 && in[0]==CONTROL_SET) {
        bool seen=options>>in[1]&1;
        if (seen!=in[3]) out[1]=CONTROL_STALE;
        else options=(unsigned char)((options&~(1<<in[1]))|in[2]<<in[1]);
        out[2]=options;
        out[3]=7;
        return CONTROL_REPLY;
    }
    if (n==WIFI_REQUEST) return wifi(in,out);
    if (n==RADIO_REQUEST) return radio(in,out);
    if (n==DHCP_REQUEST) return dhcp(in,out);
    if (n==UPLINK_REQUEST) return uplink(in,out);
    if (n==GUEST_REQUEST) return guest(in,out);
    if (n==FIRMWARE_REQUEST) return image(in,out);
    if (n==9 && in[0]>=SCHEDULE_READ && in[0]<=SCHEDULE_NOW) {
        if (in[0]!=SCHEDULE_READ && memcmp(in+5,plan,4)) out[1]=CONTROL_STALE;
        else if (in[0]==SCHEDULE_SET) memcpy(plan,in+1,4);
        memcpy(out+2,plan,4);
        out[6]=1;
        return SCHEDULE_REPLY;
    }
    if (n==9) {
        if (in[0]==LINE_SET && memcmp(in+5,line,4)) out[1]=CONTROL_STALE;
        else if (in[0]==LINE_SET) memcpy(line,in+1,4);
        memcpy(out+2,line,4);
        out[6]=1;
        return LINE_REPLY;
    }
    if (n!=KEEP_REQUEST) return 0;
    if (in[0]==REACH_READ || in[0]==REACH_SET) {
        if (in[0]==REACH_SET && in[2]!=reach_on) out[1]=WIFI_STALE;
        else if (in[0]==REACH_SET) reach_on=in[1];
        out[2]=reach_on;
        memcpy(out+4,(unsigned char[]){10,66,0,0,24,10,147,20,1},9);
        return REACH_REPLY;
    }
    unsigned char *value=in[0]==KEEP_READ || in[0]==KEEP_SET ? &months : &plain_mode;
    if (in[0]==KEEP_SET || in[0]==MODE_SET) {
        if (in[2]!=*value) out[1]=CONTROL_STALE;
        else *value=in[1];
    }
    out[2]=*value;
    return KEEP_REPLY;
}
