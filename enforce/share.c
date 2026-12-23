#define _POSIX_C_SOURCE 200809L
/* Fair use of the internet line between customers.
 *
 * When a line is full, whoever opens more connections gets more of it. Here
 * each customer gets one HTB class per direction. Half of the set speed is
 * promised to all of them in equal parts. The rest goes to whoever wants it,
 * first to High, then Normal, then Low, and in equal parts among those. An
 * idle customer costs the others nothing. Inside a class fq_codel keeps one
 * connection from delaying the rest.
 *
 *   table netdev kahaf_share   gives packets their class, drops nothing
 *   qdisc htb 4b41:            on the customer interface for download and on
 *                              the internet interface for upload
 *
 * The sender's MAC is gone when a packet leaves for the internet, so ingress
 * puts the class into the packet mark. Everything that has no class, like the
 * router's own and personal traffic, passes these queues without a limit.
 *
 * The access rules and limits in gate.c work without this and come first. */
#include "share.h"
#include <net/if.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef TC
#define TC "/sbin/tc"
#endif
#ifndef SHARE_ROUTES
#define SHARE_ROUTES "/proc/net/route"
#endif
#ifndef GATE_VERIFY
#define GATE_VERIFY 10
#endif
#define OWN "netdev kahaf_share"
#define HANDLE "4b41:"
#define MARK 0x4b410000u
#define ALL "ff00" /* the class of all customers, above GATE_MAX */
/* Bytes per turn. The kernel merges packets up to 64 KiB, and a turn below that
 * size would favour whoever sends the larger ones. A customer who uses less
 * than the promised part does not wait for these turns. */
enum { TURN=65536 };

static char text[NFT_TEXT];

size_t share_lanes(const Pass *rows,size_t count,Lane lanes[GATE_MAX])
{
    size_t used=0;
    for (size_t i=0;i<count;i++) {
        size_t j=0;
        while (j<used && lanes[j].group!=rows[i].group) j++;
        if (j==used) lanes[used++]=(Lane){rows[i].group,rows[i].priority};
    }
    return used;
}

static void devices(Text *t,const char *name,const char *before,const Pass *rows,size_t count,
                    const Lane *lanes,size_t used)
{
    for (size_t i=0;i<count;i++) {
        const unsigned char *m=rows[i].mac;
        size_t j=0;
        while (j<used && lanes[j].group!=rows[i].group) j++;
        if (!i) nft_text(t,"add element " OWN " %s { ",name);
        nft_text(t,"%s%02x:%02x:%02x:%02x:%02x:%02x : %s%0*zx",i ? "," : "",m[0],m[1],m[2],m[3],m[4],m[5],
                 before,*before=='0' ? 4 : 1,j+1);
    }
    if (count) nft_text(t," }\n");
}

size_t share_rules(const Share *s,const Pass *rows,size_t count,const Lane *lanes,size_t used,char *out,size_t size)
{
    Text t={out,size,0,false};
    bool up=s->up && s->line[0];
    nft_text(&t,"add table " OWN "\ndelete table " OWN "\ntable " OWN " {\n");
    if (s->down) nft_text(&t,"map down { type ether_addr : classid; }\n"
        "chain download {\n type filter hook egress device \"%s\" priority -5; policy accept;\n"
        " meta priority set ether daddr map @down\n}\n",s->device);
    if (up) nft_text(&t,"map up { type ether_addr : mark; }\nmap lane { type mark : classid; }\n"
        "chain sender {\n type filter hook ingress device \"%s\" priority -5; policy accept;\n"
        " meta mark set ether saddr map @up\n}\n"
        "chain upload {\n type filter hook egress device \"%s\" priority -5; policy accept;\n"
        " meta priority set meta mark map @lane\n}\n",s->device,s->line);
    nft_text(&t,"}\n");
    if (s->down) devices(&t,"down",HANDLE,rows,count,lanes,used);
    if (up) {
        devices(&t,"up","0x4b41",rows,count,lanes,used);
        for (size_t i=0;i<used;i++)
            nft_text(&t,"%s0x%x : " HANDLE "%zx",i ? "," : "add element " OWN " lane { ",MARK|(unsigned)(i+1),i+1);
        if (used) nft_text(&t," }\n");
    }
    return nft_text_size(&t);
}

size_t share_queue(const char *device,unsigned speed,const Lane *lanes,size_t used,char *out,size_t size)
{
    static const int order[]={3,0,6}; /* Normal, High, Low */
    Text t={out,size,0,false};
    unsigned total=speed*1000,part=used ? total/2/(unsigned)used : 0,burst=speed*250+3200;
    if (!part) part=1;
    /* Traffic without a class waits in a queue as long as txqueuelen, which is
     * only 3 packets on PPPoE. */
    nft_text(&t,"qdisc add dev %s root handle " HANDLE " htb default 0 direct_qlen 1000\n"
        "class add dev %s parent " HANDLE " classid " HANDLE ALL " htb rate %ukbit burst %ub cburst %ub quantum %u\n",
        device,device,total,burst,burst,TURN);
    for (size_t i=0;i<used;i++)
        nft_text(&t,"class add dev %s parent " HANDLE ALL " classid " HANDLE "%zx htb rate %ukbit ceil %ukbit "
            "cburst %ub prio %d quantum %u\n",device,i+1,part,total,burst,order[lanes[i].priority],TURN);
    return nft_text_size(&t);
}

/* Few flows: this may exist 2048 times in each direction. */
size_t share_leaves(const char *device,size_t used,char *out,size_t size)
{
    Text t={out,size,0,false};
    for (size_t i=0;i<used;i++)
        nft_text(&t,"qdisc add dev %s parent " HANDLE "%zx fq_codel limit 256 flows 64 quantum 1514 "
            "memory_limit 1mb\n",device,i+1);
    return nft_text_size(&t);
}

int share_root(const char *listing)
{
    char kind[32],handle[32];
    for (const char *line=listing;line && *line;line=strchr(line,'\n') ? strchr(line,'\n')+1 : NULL) {
        size_t n=strcspn(line,"\n");
        const char *root=strstr(line," root");
        if (!root || root>=line+n || sscanf(line,"qdisc %31s %31s",kind,handle)!=2) continue;
        return !strcmp(handle,"0:") ? 0 : !strcmp(kind,"htb") && !strcmp(handle,HANDLE) ? 1 : -1;
    }
    return 0;
}

bool share_line(const char *routes,char out[16])
{
    unsigned best=0;
    out[0]=0;
    for (const char *line=routes;(line=strchr(line,'\n'));) {
        char name[16];
        unsigned to,via,flags,used,count,metric,mask;
        line++;
        if (sscanf(line,"%15s %x %x %x %u %u %u %x",name,&to,&via,&flags,&used,&count,&metric,&mask)!=8 ||
            to || mask || !(flags&1) || (out[0] && metric>=best)) continue;
        best=metric;
        memcpy(out,name,sizeof name);
    }
    return out[0]!=0;
}

/* From here on the real system. */
static bool tc(char *const args[],const char *input,size_t length,char *out,size_t size)
{
    return nft_run(TC,args,input,length,out,size);
}

static bool batch(const char *input,size_t length)
{
    char *const args[]={TC,"-batch","/proc/self/fd/0",NULL};
    return !length || (length<NFT_TEXT && tc(args,input,length,NULL,0));
}

static int root(const char *device)
{
    char out[8192];
    char *const args[]={TC,"qdisc","show","dev",(char *)device,"root",NULL};
    return tc(args,NULL,0,out,sizeof out) ? share_root(out) : -2;
}

/* Finds our queues by their handle, also those that a crash left behind on an
 * interface that is no longer in use. */
void share_remove(void)
{
    char *const args[]={TC,"qdisc","show",NULL};
    if (access(TC,X_OK)) return;
    if (tc(args,NULL,0,text,sizeof text))
        for (char *line=text;line && *line;line=strchr(line,'\n') ? strchr(line,'\n')+1 : NULL) {
            char name[16];
            if (sscanf(line,"qdisc htb " HANDLE " dev %15s root",name)!=1) continue;
            char *const gone[]={TC,"qdisc","del","dev",name,"root",NULL};
            tc(gone,NULL,0,NULL,0);
        }
    nft_remove(OWN);
}

/* Changes whenever a rule, a customer or a class does. Counters are left out. */
static bool look(const Share *s,uint64_t *signature)
{
    *signature=0;
    if (!nft_list(OWN,text)) return false;
    for (char *line=text,*next;line && *line;line=next) {
        next=strchr(line,'\n');
        if (next) *next++=0;
        *signature+=nft_digest(line+strspn(line," \t"));
    }
    const char *const names[]={s->down ? s->device : "",s->up ? s->line : ""};
    for (int i=0;i<2;i++) {
        char *const args[]={TC,"class","show","dev",(char *)names[i],NULL};
        if (!names[i][0]) continue;
        if (root(names[i])!=1 || !tc(args,NULL,0,text,sizeof text)) return false;
        for (char *line=text,*next;line && *line;line=next) {
            next=strchr(line,'\n');
            if (next) *next++=0;
            if (!strncmp(line,"class htb ",10)) *signature+=nft_digest(line)*(uint64_t)(i+2);
        }
    }
    return true;
}

static bool queue(const char *device,unsigned speed,const Lane *lanes,size_t used)
{
    if (!batch(text,share_queue(device,speed,lanes,used,text,sizeof text))) return false;
    /* Without fq_codel each customer has a plain queue. Sharing still works. */
    if (!batch(text,share_leaves(device,used,text,sizeof text)))
        fprintf(stderr,"kahaf-policy: no fq_codel on %s, customers share the line with plain queues\n",device);
    return true;
}

static uint32_t install(Share *s,const Pass *rows,size_t count)
{
    static Lane lanes[GATE_MAX];
    size_t used=share_lanes(rows,count,lanes);
    bool up=s->up && s->line[0];
    share_remove();
    if (access(TC,X_OK)) return SHARE_FAILED;
    if ((s->down && root(s->device)<0) || (up && root(s->line)<0)) return SHARE_FOREIGN;
    if ((s->down && !queue(s->device,s->down,lanes,used)) || (up && !queue(s->line,s->up,lanes,used)) ||
        !nft_apply(text,share_rules(s,rows,count,lanes,used,text,sizeof text)) ||
        !look(s,&s->signature)) return SHARE_FAILED;
    return s->up && !up ? SHARE_NO_LINE : SHARE_ON;
}

static int64_t seconds(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC,&now) ? 0 : now.tv_sec;
}

uint32_t share_step(Share *s,const Pass *rows,size_t count,bool changed)
{
    static const char *const said[SHARE_STATES]={"off","on",
        "not possible. It needs tc and the HTB kernel module","off, because another program owns the queue",
        "on for download only. There is no internet connection to measure upload"};
    char line[16]="";
    if (!s->down && !s->up) return SHARE_OFF;
    FILE *f=s->up ? fopen(SHARE_ROUTES,"re") : NULL;
    if (f) {
        char routes[8192];
        routes[fread(routes,1,sizeof routes-1,f)]=0;
        fclose(f);
        if (share_line(routes,line) && !strcmp(line,s->device)) line[0]=0;
    }
    unsigned index=if_nametoindex(s->device),far=line[0] ? if_nametoindex(line) : 0;
    int64_t now=seconds();
    bool moved=index!=s->index || far!=s->far || strcmp(line,s->line);
    if (!changed && !moved && now<s->next) return s->state;
    uint64_t signature;
    if (changed || moved || !s->valid || !look(s,&signature) || signature!=s->signature) {
        uint32_t before=s->state;
        memcpy(s->line,line,sizeof line);
        s->index=index;
        s->far=far;
        s->state=install(s,rows,count);
        s->valid=s->state==SHARE_ON || s->state==SHARE_NO_LINE;
        if (!s->valid) share_remove();
        if (s->state!=before) fprintf(stderr,"kahaf-policy: fair sharing of the line is %s\n",said[s->state]);
    }
    s->next=now+GATE_VERIFY;
    return s->state;
}
