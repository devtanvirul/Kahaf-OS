#define _GNU_SOURCE
#include "../../enforce/gate.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static char text[NFT_TEXT];

static bool parse(const char *listing,const Gate *g,uint64_t *sum)
{
    static char copy[4096];
    assert(strlen(listing)<sizeof copy);
    strcpy(copy,listing);
    return gate_parse(copy,g,sum);
}

/* What nft may ever receive from this program. */
static void harmless(const char *input)
{
    const char *bad[]={"reject","queue","mark","nat","redirect","jump","goto","masquerade","dup",
        "fwd","notrack","limit","flowtable","ruleset","inet","fw4","include","define","\\","policy drop"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(!strstr(input,bad[i]));
    for (const char *line=input;(line=strstr(line,"table "));line++)
        assert(!strncmp(line,"table netdev kahaf_policy",25));
    size_t drops=0;
    for (const char *at=input;(at=strstr(at,"drop"));at++) {
        assert(!strncmp(at-26,"meta protocol { ip, ip6 } ",26));
        drops++;
    }
    assert(drops==2);
}

static const char head[]="table netdev kahaf_policy { # handle 5\n\tset self4 { # handle 1\n\t\ttype ipv4_addr\n"
    "\t\telements = { 10.66.0.1 }\n\t}\n\tset allowed { # handle 3\n\t\ttype ether_addr\n";
static const char tail[]="\t}\n\tchain upload { # handle 4\n"
    "\t\ttype filter hook ingress device \"br-customer\" priority -10; policy accept;\n"
    "\t\tether saddr @allowed accept # handle 9\n\t\tmeta protocol { ip, ip6 } drop # handle 10\n\t}\n"
    "\tchain download { # handle 6\n"
    "\t\ttype filter hook egress device \"br-customer\" priority -10; policy accept;\n"
    "\t\tether daddr & 01:00:00:00:00:00 == 01:00:00:00:00:00 accept # handle 11\n"
    "\t\tmeta protocol { ip, ip6 } drop # handle 13\n\t}\n}\n";

int main(void)
{
    static GateRequest r;
    r=(GateRequest){GATE_SET,2,{{1,{2,0xab,0,0,0,1},{0}},{2,{2,0xab,0,0,0,2},{0}}}};
    size_t size=offsetof(GateRequest,rows)+2*sizeof(Pass);
    assert(gate_valid(&r,size) && !gate_valid(&r,size-1) && !gate_valid(&r,size+1) && !gate_valid(&r,3));
    r.op=0; assert(!gate_valid(&r,size)); r.op=3; assert(!gate_valid(&r,size));
    r.op=GATE_CHECK; assert(!gate_valid(&r,size)); r.op=GATE_SET;
    r.count=GATE_MAX+1; assert(!gate_valid(&r,sizeof r)); r.count=2;
    r.rows[1].key=1; assert(!gate_valid(&r,size));
    r.rows[1].key=0; assert(!gate_valid(&r,size));
    r.rows[1].key=UINT64_MAX; assert(!gate_valid(&r,size)); r.rows[1].key=2;
    r.rows[1].mac[5]=1; assert(!gate_valid(&r,size)); r.rows[1].mac[5]=2;
    r.rows[1].mac[0]=3; assert(!gate_valid(&r,size)); r.rows[1].mac[0]=2;
    r.rows[1].zero[1]=1; assert(!gate_valid(&r,size)); r.rows[1].zero[1]=0;
    memset(r.rows[1].mac,0,6); assert(!gate_valid(&r,size));
    r.count=0; assert(gate_valid(&r,offsetof(GateRequest,rows))); /* nobody may pass */
    puts("PASS privileged request limits, duplicates and unusable addresses");

    static Gate g;
    strcpy(g.device,"br-customer");
    g.count=GATE_MAX;
    g.self.v4=g.self.v6=NFT_ADDRESSES;
    memset(g.self.a4,255,sizeof g.self.a4);
    memset(g.self.a6,255,sizeof g.self.a6);
    for (int i=0;i<GATE_MAX;i++)
        g.rows[i]=(Pass){(uint64_t)i+1,{2,0,0,(unsigned char)(i>>8),(unsigned char)i,1},{0}};
    size_t n=gate_create(&g,text,sizeof text);
    assert(n<sizeof text && strlen(text)==n);
    harmless(text);
    assert(gate_create(&g,text,1000)==1000); /* reported as full, never used */
    g.count=0;
    assert(gate_create(&g,text,sizeof text)<sizeof text && !strstr(text,"allowed {  }"));
    assert(!strstr(text,"element netdev kahaf_policy allowed"));
    harmless(text);
    puts("PASS largest table fits, touches only its own table and drops only unlisted IP frames");

    static char list[4096];
    uint64_t sum,again;
    g.count=2;
    snprintf(list,sizeof list,"%s\t\telements = { 02:ab:00:00:00:01,\n\t\t\t     02:ab:00:00:00:02 }\n%s",head,tail);
    assert(parse(list,&g,&sum));
    snprintf(list,sizeof list,"%s\t\telements = { 02:ab:00:00:00:02,\n\t\t\t     02:ab:00:00:00:01 }\n%s",head,tail);
    assert(parse(list,&g,&again) && again==sum);
    snprintf(list,sizeof list,"%s\t\telements = { 02:ab:00:00:00:02,\n\t\t\t     02:ab:00:00:00:03 }\n%s",head,tail);
    assert(parse(list,&g,&again) && again!=sum);
    snprintf(list,sizeof list,"%s\t\telements = { 02:ab:00:00:00:02 }\n%s",head,tail);
    assert(!parse(list,&g,&again));
    snprintf(list,sizeof list,"%s%s",head,tail);
    assert(!parse(list,&g,&again));
    g.count=0;
    assert(parse(list,&g,&again) && !parse("",&g,&again) && !parse(head,&g,&again));
    char *rule=strstr(list," drop # handle 13");
    memcpy(rule," accept",7);
    assert(!parse(list,&g,&again)); /* a verdict is missing */
    strcpy(g.device,"eth9");
    assert(!parse(tail,&g,&again)); /* another interface */
    assert(!gate_foreign(tail,"br-customer") && gate_foreign(tail,"br-cust") && gate_foreign(tail,"eth9"));
    assert(!gate_foreign("table netdev x {\n}\n","eth9"));
    puts("PASS listing: order, foreign edits, missing passes, verdicts and other interfaces");
    return 0;
}
