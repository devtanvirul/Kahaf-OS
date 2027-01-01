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
        "fwd","notrack","flowtable","ruleset","inet","fw4","include","define","\\","policy drop"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(!strstr(input,bad[i]));
    for (const char *line=input;(line=strstr(line,"table "));line++)
        assert(!strncmp(line,"table netdev kahaf_policy",25));
    size_t drops=0;
    for (const char *at=input;(at=strstr(at,"drop"));at++) {
        if (!strncmp(at-8,"map @up ",8) || !strncmp(at-10,"map @down ",10)) { drops++; continue; }
        assert(!strncmp(at-26,"meta protocol { ip, ip6 } ",26) || !strncmp(at-32,"meta protocol { 8021q, 8021ad } ",32));
        drops++;
    }
    assert(drops==5);
    /* Frames of other VLANs pass. A priority tag alone changes nothing. */
    assert(strstr(input," vlan id != 0 accept\n ether type 8021ad vlan id != 0 accept\n"
        " ether type { 8021q, 8021ad } meta protocol { 8021q, 8021ad } drop\n ip daddr @self4 accept\n"));
}

/* After a plan has ended: what stays open, for whom and how fast. */
static void open_addresses(void)
{
    static GateRequest r;
    static Gate g;
    r=(GateRequest){GATE_SET,2,{{1,1,20,0,{2,0,0,0,0,1},{0},0,0,0},{2,2,0,0,{2,0,0,0,0,2},{0},0,0,1}}};
    size_t size=offsetof(GateRequest,rows)+2*sizeof(Pass);
    assert(gate_valid(&r,size));
    r.rows[1].late=2; assert(!gate_valid(&r,size)); r.rows[1].late=1;
    r.rows[1].down=1; assert(!gate_valid(&r,size)); r.rows[1].down=0;
    r.rows[1].grace=1; assert(!gate_valid(&r,size)); r.rows[1].grace=0;
    r.rows[0].down=0; r.rows[1].group=1; assert(!gate_valid(&r,size)); r.rows[1].group=2;
    r.rows[0].late=1; r.rows[1].late=0; assert(!gate_valid(&r,size)); /* the others come first */
    OpenRequest o={GATE_ENDED,2,128,{{104,18,13,30},{157,240,254,61}}};
    size=offsetof(OpenRequest,to)+8;
    assert(gate_open_valid(&o,size) && !gate_open_valid(&o,size-1) && !gate_open_valid(&o,size+4) && !gate_open_valid(&o,4));
    o.pace=1025; assert(!gate_open_valid(&o,size)); o.pace=128;
    o.op=GATE_SET; assert(!gate_open_valid(&o,size)); o.op=GATE_ENDED;
    static const unsigned char no[][4]={{0,1,1,1},{10,66,0,1},{127,0,0,1},{192,168,1,1},{172,16,0,1},{172,31,9,9},{100,64,0,1},
        {169,254,1,1},{224,0,0,1},{255,255,255,255},{157,240,254,61}},yes[][4]={{172,32,0,1},{172,67,213,218},{100,128,0,1},{192,169,0,1},{11,0,0,1}};
    for (size_t i=0;i<sizeof no/4;i++) { memcpy(o.to[0],no[i],4); assert(!gate_open_valid(&o,size)); }
    for (size_t i=0;i<sizeof yes/4;i++) { memcpy(o.to[0],yes[i],4); assert(gate_open_valid(&o,size)); }
    strcpy(g.device,"br-customer");
    g.port=8080;
    memcpy(g.portal,(unsigned char[]){10,66,0,1},4);
    memcpy(g.self.a4[0],g.portal,4);
    g.self.v4=1;
    g.count=2;
    g.rows[0]=(Pass){1,1,20,0,{2,0,0,0,0,1},{0},0,0,0};
    g.rows[1]=(Pass){2,2,0,0,{2,0,0,0,0,2},{0},0,0,1};
    assert(gate_passing(&g)==1 && gate_create(&g,text,sizeof text)<sizeof text);
    /* Nothing is open without a speed, and the device never counts as allowed. */
    assert(!strstr(text,"open4") && strstr(text,"allowed { 02:00:00:00:00:01 }\n") && !strstr(text,"02:00:00:00:00:02"));
    harmless(text);
    g.pace=128;
    g.opens=2;
    memcpy(g.open,(unsigned char[2][4]){{104,18,13,30},{157,240,254,61}},8);
    assert(gate_create(&g,text,sizeof text)<sizeof text);
    const char *up=strstr(text," ether saddr @allowed accept\n ether saddr @late ip daddr @open4 tcp dport != 80 update @slow_up "
        "{ ether saddr limit rate over 16000 bytes/second burst 131072 bytes } drop\n ether saddr @late ip daddr @open4 tcp dport != 80 accept\n"
        " ip protocol tcp tcp dport 80 update @origin");
    const char *down=strstr(text," ether daddr @allowed accept\n ether daddr @late ip saddr @open4 tcp sport != 80 update @slow_down "
        "{ ether daddr limit rate over 16000 bytes/second burst 131072 bytes } drop\n ether daddr @late ip saddr @open4 tcp sport != 80 accept\n"
        " meta protocol { ip, ip6 } drop\n}\n");
    assert(up && down && up<down && strstr(text,"late { 02:00:00:00:00:02 }\n") && strstr(text,"open4 { 104.18.13.30,157.240.254.61 }\n") &&
        strstr(text,"allowed { 02:00:00:00:00:01 }\n"));
    g.rows[1].late=0;
    assert(gate_create(&g,text,sizeof text)<sizeof text && !strstr(text,"open4")); /* nobody needs it */
    /* The largest table of this kind. */
    g.count=GATE_MAX;
    g.opens=OPEN_MAX;
    memset(g.open,200,sizeof g.open);
    for (int i=0;i<GATE_MAX;i++)
        g.rows[i]=(Pass){INT64_MAX-(uint64_t)i,INT64_MAX-(uint64_t)i,0,0,{2,0,0,(unsigned char)(i>>8),(unsigned char)i,1},{0},0,0,1};
    assert(!gate_passing(&g) && gate_create(&g,text,sizeof text)<sizeof text && !strstr(text,"element netdev kahaf_policy allowed"));
    puts("PASS after a plan has ended: only public addresses, TCP without port 80, one slow bucket for each device");
}

static const char head[]="table netdev kahaf_policy { # handle 5\n\tset self4 { # handle 1\n\t\ttype ipv4_addr\n"
    "\t\telements = { 10.66.0.1 }\n\t}\n\tset allowed { # handle 3\n\t\ttype ether_addr\n";
static const char tail[]="\t}\n\tmap down { # handle 7\n\t\ttype ether_addr : limit\n"
    "\t\telements = { 02:ab:00:00:00:01 : \"d1\" }\n\t}\n\tchain upload { # handle 4\n"
    "\t\ttype filter hook ingress device \"br-customer\" priority -10; policy accept;\n"
    "\t\tvlan id != 0 accept # handle 14\n\t\tether type 8021ad vlan id != 0 accept # handle 15\n"
    "\t\tether type { 8021q, 8021ad } meta protocol { 8021q, 8021ad } drop # handle 16\n"
    "\t\tlimit name ether saddr map @up drop # handle 8\n\t\tether saddr @allowed accept # handle 9\n\t\tmeta protocol { ip, ip6 } drop # handle 10\n\t}\n"
    "\tchain download { # handle 6\n"
    "\t\ttype filter hook egress device \"br-customer\" priority -10; policy accept;\n"
    "\t\tether daddr & 01:00:00:00:00:00 == 01:00:00:00:00:00 accept # handle 11\n"
    "\t\tlimit name ether daddr map @down drop # handle 12\n"
    "\t\tmeta protocol { ip, ip6 } drop # handle 13\n\t}\n}\n";

int main(void)
{
    static GateRequest r;
    r=(GateRequest){GATE_SET,2,{{1,1,0,0,{2,0xab,0,0,0,1},{0},0,0,0},{2,2,0,0,{2,0xab,0,0,0,2},{0},0,0,0}}};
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
    r.rows[1].group=0; assert(!gate_valid(&r,size)); r.rows[1].group=2;
    r.rows[1].grace=2; assert(!gate_valid(&r,size)); r.rows[1].grace=1; assert(gate_valid(&r,size));
    r.rows[1].group=1; assert(!gate_valid(&r,size)); r.rows[1].group=2; r.rows[1].grace=0; /* one customer, one state */
    r.rows[1].down=GATE_RATE+1; assert(!gate_valid(&r,size)); r.rows[1].down=GATE_RATE;
    assert(gate_valid(&r,size));
    r.rows[1].group=1; assert(!gate_valid(&r,size)); /* one customer, one limit */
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
        g.rows[i]=(Pass){INT64_MAX-(uint64_t)i,INT64_MAX-(uint64_t)i,GATE_RATE,GATE_RATE,
            {2,0,0,(unsigned char)(i>>8),(unsigned char)i,1},{0},0,0,0};
    size_t n=gate_create(&g,text,sizeof text);
    assert(n<sizeof text && strlen(text)==n);
    harmless(text);
    assert(gate_create(&g,text,1000)==1000); /* reported as full, never used */
    g.count=0;
    assert(gate_create(&g,text,sizeof text)<sizeof text && !strstr(text,"allowed {  }"));
    assert(!strstr(text,"element netdev kahaf_policy allowed"));
    harmless(text);
    g.count=3;
    g.rows[0]=(Pass){1,7,20,0,{2,0,0,0,0,1},{0},0,0,0};
    g.rows[1]=(Pass){2,7,20,0,{2,0,0,0,0,2},{0},0,0,0};
    g.rows[2]=(Pass){3,8,0,3,{2,0,0,0,0,3},{0},0,0,0};
    assert(gate_create(&g,text,sizeof text)<sizeof text);
    harmless(text);
    assert(strstr(text,"limit d7 { rate over 2500000 bytes/second burst 131072 bytes; }\nlimit u8 { rate over 375000 "
        "bytes/second burst 131072 bytes; }\nset "));
    assert(strstr(text," down { 02:00:00:00:00:01 : \"d7\",02:00:00:00:00:02 : \"d7\" }\n") &&
        strstr(text," up { 02:00:00:00:00:03 : \"u8\" }\n"));
    puts("PASS one shared bucket per limited customer and direction");
    g.count=0;
    /* The notice page, and only at an address that the router has. */
    g.port=8080;
    memcpy(g.portal,(unsigned char[]){10,66,0,1},4);
    assert(!gate_portal(&g) && gate_create(&g,text,sizeof text)<sizeof text && !strstr(text,"origin") && !strstr(text,"asked"));
    memcpy(g.self.a4[NFT_ADDRESSES-1],g.portal,4);
    assert(gate_portal(&g) && gate_create(&g,text,sizeof text)<sizeof text);
    harmless(text);
    const char *up=strstr(text," ether saddr @allowed accept\n ip protocol tcp tcp dport 80 update @origin "
        "{ ip saddr . tcp sport : ip daddr } ip daddr set 10.66.0.1 tcp dport set 8080 accept\n"
        " ip protocol udp udp dport 53 update @asked { ip saddr . udp sport . @th,64,16 : ip daddr } ip daddr set 10.66.0.1 accept\n"
        " meta protocol { ip, ip6 } drop\n");
    const char *down=strstr(text," ip saddr 10.66.0.1 tcp sport 8080 ip saddr set ip daddr . tcp dport map @origin tcp sport set 80\n"
        " ip saddr 10.66.0.1 udp sport 53 ip saddr set ip daddr . udp dport . @th,64,16 map @asked\n}\n");
    assert(up && down && up<down && down>strstr(text,"chain answer {\n type filter hook egress device \"br-customer\" priority 10;"));
    assert(!strstr(text,"remind") && !strstr(text,"dscp")); /* nobody in the grace period */
    /* The reminder comes before the pass of the device, and only for connections to port 80. */
    g.count=3;
    g.rows[1].grace=1;
    assert(gate_create(&g,text,sizeof text)<sizeof text);
    harmless(text);
    const char *join=strstr(text," ip daddr 255.255.255.255 udp dport 67 ether saddr @fresh update @remind { ether saddr } delete @fresh { ether saddr }\n meta pkttype != host accept\n");
    const char *ask=strstr(text," tcp dport 80 tcp flags & (syn | ack) == syn ether saddr @remind ip ttl { 64, 128, 255 } ip saddr . ip daddr != @beyond update @led "
        "{ ip saddr . tcp sport . ip daddr }\n tcp dport 80 ip saddr . tcp sport . ip daddr @led update @origin { ip saddr . tcp sport : ip daddr } "
        "ip daddr set 10.66.0.1 tcp dport set 8080 accept\n limit name ether saddr map @up drop\n ether saddr @allowed accept\n");
    assert(join && ask && join<ask && ask>strstr(text," ip daddr @self4 accept\n") && !strstr(text,"443"));
    /* Behind the router of a customer, without a request for an address. Given up when nobody answers. */
#define FAR " tcp dport 80 tcp flags & (syn | ack) == syn ether saddr @grace ip ttl != { 64, 128, 255 } ip saddr . ip daddr != @beyond"
    /* Every new connection first forgets the last use of its port. */
    const char *far=strstr(text," ip6 daddr fe80::/10 accept\n"
        " tcp dport 80 tcp flags & (syn | ack) == syn delete @origin { ip saddr . tcp sport : ip daddr }\n"
        " tcp dport 80 tcp flags & (syn | ack) == syn delete @led { ip saddr . tcp sport . ip daddr }\n"
        FAR " ether saddr != @waiting add @waiting { ether saddr } update @patient { ether saddr }\n"
        FAR " ether saddr @patient update @led { ip saddr . tcp sport . ip daddr }\n");
    assert(far && far<ask);
    assert(gate_behind(63) && gate_behind(127) && gate_behind(254) && gate_behind(62) &&
        !gate_behind(64) && !gate_behind(128) && !gate_behind(255));
    /* A bare ACK loses its sign before any rule could act on it. */
    assert(strstr(text," ip saddr 10.66.0.1 tcp sport 8080 tcp flags & (fin | psh | rst) == 0 ip dscp set 0\n"
        " ip saddr 10.66.0.1 tcp sport 8080 ip dscp 1 "));
    assert(strstr(text,"add element netdev kahaf_policy grace { 02:00:00:00:00:02 }\n") &&
        strstr(text,"set remind { type ether_addr; size 2048; flags dynamic,timeout; timeout 60s; }\n"));
    g.port=0;
    assert(!gate_portal(&g) && gate_create(&g,text,sizeof text)<sizeof text && !strstr(text,"remind"));
    /* The largest table with a reminder for everybody. */
    g.port=8080;
    g.count=GATE_MAX;
    for (int i=0;i<GATE_MAX;i++)
        g.rows[i]=(Pass){INT64_MAX-(uint64_t)i,INT64_MAX-(uint64_t)i,GATE_RATE,GATE_RATE,
            {2,0,0,(unsigned char)(i>>8),(unsigned char)i,1},{0},1,0,0};
    assert(gate_create(&g,text,sizeof text)<sizeof text && strstr(text,"dscp"));
    harmless(text);
    g.count=0;
    g.port=0;
    puts("PASS reminder rules: only with a page and somebody in the grace period, web connections only");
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
    static char visited[1024];
    const char *map="\tmap origin { # handle 9\n\t\ttypeof ip saddr . tcp sport : ip daddr\n\t\tsize 1024\n%s\t}\n";
    snprintf(visited,sizeof visited,map,"");
    snprintf(list,sizeof list,"%s%s%s",head,"\t}\n",visited);
    strcat(list,tail+3);
    assert(parse(list,&g,&sum));
    snprintf(visited,sizeof visited,map,"\t\telements = { 10.66.0.12 . 4000 expires 57s : 192.0.2.2,\n\t\t\t     10.66.0.12 . 4001 expires 9s : 192.0.2.3 }\n");
    snprintf(list,sizeof list,"%s%s%s",head,"\t}\n",visited);
    strcat(list,tail+3);
    assert(parse(list,&g,&again) && again==sum); /* visitors are no foreign edit */
    snprintf(list,sizeof list,"%s\t}\n\tmap asked { # handle 9\n\t}\n%s",head,tail+3);
    assert(parse(list,&g,&again));
    sum=again;
    snprintf(list,sizeof list,"%s\t}\n\tmap asked { # handle 9\n\t\telements = { 10.66.0.12 . 4000 . 0x1234 expires 7s : 8.8.8.8,\n"
        "\t\t\t     10.66.0.12 . 4000 . 0x1235 expires 7s : 1.1.1.1 }\n\t}\n%s",head,tail+3);
    assert(parse(list,&g,&again) && again==sum); /* neither are their questions */
    static const char *const sets[]={"seen","fresh","remind","led","beyond","waiting","patient","slow_up","slow_down","grace","late","open4"};
    for (size_t i=0;i<sizeof sets/sizeof *sets;i++) {
        uint64_t before;
        snprintf(list,sizeof list,"%s\t}\n\tset %s { # handle 9\n\t}\n",head,sets[i]);
        strcat(list,tail+3);
        assert(parse(list,&g,&before));
        snprintf(list,sizeof list,"%s\t}\n\tset %s { # handle 9\n\t\telements = { 02:ab:00:00:00:01 expires 9s,\n\t\t\t 02:ab:00:00:00:02 expires 9s }\n\t}\n",head,sets[i]);
        strcat(list,tail+3);
        assert(parse(list,&g,&again) && (again==before)==(i<9)); /* the lists of devices and addresses are ours */
    }
    snprintf(list,sizeof list,"%s%s%s",head,"\t}\n",visited);
    strcat(list,tail+3);
    assert(parse(list,&g,&sum));
    snprintf(list,sizeof list,"%s%s%s",head,"\t}\n",visited);
    strcat(list,tail+3);
    strstr(list,"1024")[0]='2';
    assert(parse(list,&g,&again) && again!=sum);
    g.port=8080;
    memcpy(g.self.a4[0],g.portal,4);
    assert(!parse(list,&g,&again)); /* the answering chain is missing */
    g.port=0;
    snprintf(list,sizeof list,"%s%s",head,tail);
    assert(parse(list,&g,&again) && !parse("",&g,&again) && !parse(head,&g,&again));
    char *rule=strstr(list," drop # handle 13");
    memcpy(rule," accept",7);
    assert(!parse(list,&g,&again)); /* a verdict is missing */
    strcpy(g.device,"eth9");
    assert(!parse(tail,&g,&again)); /* another interface */
    assert(!gate_foreign(tail,"br-customer") && gate_foreign(tail,"br-cust") && gate_foreign(tail,"eth9"));
    assert(!gate_foreign("table netdev x {\n}\n","eth9"));
    open_addresses();
    puts("PASS listing: order, foreign edits, missing passes, verdicts and other interfaces");
    return 0;
}
