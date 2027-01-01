#define _POSIX_C_SOURCE 200809L
/* The privileged side. It owns one table that lets registered devices pass:
 *   table netdev kahaf_policy
 *
 * Upload is matched by source MAC on ingress and download by destination MAC
 * on egress of the customer interface. Both are checked for every packet, so
 * a block cuts connections that already exist, in IPv4 and IPv6, and does not
 * depend on addresses, marks, conntrack or fw4.
 *
 * Always passed: anything to or from the router's own addresses (DHCP, DNS,
 * portal), broadcast and multicast, ARP and other protocols, and VLAN-tagged
 * frames, which belong to another interface. Other interfaces have no hook.
 * A tag with VLAN ID 0 only carries a priority. The kernel routes such a packet
 * like one without a tag, so the same rules apply to it. A second tag inside
 * would hide the packet from them, so that is dropped for everybody.
 *
 * A customer with a speed limit gets one token bucket per direction, shared by
 * all of the customer's devices. Packets above the rate are dropped, which
 * makes TCP slow down. The order between customers is in share.c.
 * Traffic with the router itself is not limited.
 *
 * With a notice page, a plain web request (TCP port 80) of a blocked device is
 * answered by that page instead of being dropped: the destination becomes the
 * portal on ingress, and the reply gets the old address back on egress, after
 * the collector, so that these packets are not counted as usage. That is
 * how phones notice the page. The rewrite happens here and not with NAT, so the
 * request can only reach the router and no mistake elsewhere lets it out.
 *
 * A check begins with a name. A phone asks the router for it, but behind another
 * router that has a name server of its own, such as 8.8.8.8, the question would
 * be dropped here and the phone never looks for the page. So with a notice page
 * the router answers the name questions (UDP port 53) of blocked devices, whoever they
 * are for. They could ask it directly before, so this opens nothing new. The
 * number of the question tells two servers apart that are asked from one port.
 *
 * A device in the grace period keeps its internet, but gets a reminder each time
 * it joins the Wi-Fi: only its connection check should find the notice page.
 * A phone that joins asks for an address by broadcast. After SILENCE seconds
 * without any packet that counts as a new connection, a short loss of signal
 * does not. For at most ASKING seconds its new connections to TCP port 80 then
 * lead to the portal. HTTPS and everything else is never touched. The portal
 * answers with a sign, see gate.h:
 *   CLOSE  the reminder is over, so the next check reaches the real server
 *   HOLD   the page is open, so wait for its end, but at most OPEN seconds
 *   WAVE   not a check. The device reaches this address directly from now on
 * A portal that does not run is answered by the kernel with a reset, which also
 * closes. If nothing answers at all, the time limit ends it. In every doubt,
 * and when a set is full, the packet goes to the internet as usual.
 *
 * A phone behind the router of a customer asks that router for its address, so
 * nothing here shows that it joined. Its packets have one hop less, see gate.h.
 * Connections of such devices to TCP port 80 lead to the portal during the whole
 * grace period, and portal/crowd.c tells which check gets the page. An address
 * that is asked for something else is then reached directly for BEYOND seconds.
 * If the portal leaves a router without an answer for PATIENCE seconds, or
 * refuses, that router is left alone for RECOVER seconds.
 *
 * A customer whose plan has ended can still reach the addresses that the owner
 * keeps open, for example to pay: TCP only, no port 80, which shows the notice
 * page, and slowly. Which addresses belong to which name is decided by the other
 * process, see open.c. This one takes public IPv4 addresses and nothing else.
 *
 * Priority -10 runs before the collector at 0, which then never counts a
 * blocked packet. Accept ends only this chain, so fw4 still decides. */
#include "gate.h"
#include <net/if.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define OWN "netdev kahaf_policy"
#ifndef GATE_VERIFY /* Shorter only in tests/policy_service.sh. */
#define GATE_VERIFY 10
#endif
#ifndef GATE_SILENCE /* Shorter only in tests/policy_service.sh. */
#define GATE_SILENCE 5
#endif
#ifndef GATE_ASKING
#define GATE_ASKING 60
#endif
#define GATE_OPEN 75 /* The longest reminder takes 60 seconds. */
#define GATE_BEYOND 600
#ifndef GATE_PATIENCE
#define GATE_PATIENCE 10
#endif
#ifndef GATE_RECOVER
#define GATE_RECOVER 300
#endif
#define BEHIND " tcp dport 80 tcp flags & (syn | ack) == syn ether saddr @grace ip ttl != " GATE_DIRECT \
    " ip saddr . ip daddr != @beyond"

bool gate_valid(const GateRequest *r,size_t bytes)
{
    size_t head=offsetof(GateRequest,rows);
    if (bytes<head || r->count>GATE_MAX || bytes!=head+r->count*sizeof *r->rows ||
        (r->op!=GATE_SET && r->op!=GATE_CHECK) || (r->op==GATE_CHECK && r->count)) return false;
    static const unsigned char none[6];
    for (size_t i=0;i<r->count;i++) {
        const Pass *p=&r->rows[i];
        if (!p->key || p->key>INT64_MAX || !p->group || p->group>INT64_MAX ||
            p->down>GATE_RATE || p->up>GATE_RATE || (p->mac[0]&1) || !memcmp(p->mac,none,6) ||
            (p->late && (p->down || p->up || p->grace || p->priority)) || (i && r->rows[i-1].late>p->late) ||
            memcmp(p->zero,none,3) || p->late>1 || p->grace>1 || p->priority>2) return false;
        for (size_t j=0;j<i;j++) {
            const Pass *q=&r->rows[j];
            if (q->key==p->key || !memcmp(q->mac,p->mac,6) ||
                (q->group==p->group && (q->down!=p->down || q->up!=p->up || q->grace!=p->grace ||
                q->priority!=p->priority || q->late!=p->late))) return false;
        }
    }
    return true;
}

bool gate_open_valid(const OpenRequest *r,size_t bytes)
{
    size_t head=offsetof(OpenRequest,to);
    if (bytes<head || r->op!=GATE_ENDED || r->count>OPEN_MAX || bytes!=head+r->count*sizeof *r->to || r->pace>1024) return false;
    for (size_t i=0;i<r->count;i++) {
        const unsigned char *a=r->to[i];
        /* Never this network, the owner's, the line or a group. */
        if (!a[0] || a[0]==10 || a[0]==127 || a[0]>=224 || (a[0]==100 && a[1]>=64 && a[1]<128) || (a[0]==169 && a[1]==254) ||
            (a[0]==172 && a[1]>=16 && a[1]<32) || (a[0]==192 && a[1]==168)) return false;
        for (size_t j=0;j<i;j++) if (!memcmp(a,r->to[j],4)) return false;
    }
    return true;
}

size_t gate_passing(const Gate *gate)
{
    size_t n=0;
    while (n<gate->count && !gate->rows[n].late) n++;
    return n;
}

static bool opens(const Gate *gate) { return gate->pace && gate_passing(gate)<gate->count; }

static void open_elements(Text *t,const Gate *next)
{
    for (size_t i=0;i<next->opens;i++) {
        const unsigned char *a=next->open[i];
        nft_text(t,"%s%u.%u.%u.%u",i ? "," : "add element " OWN " open4 { ",a[0],a[1],a[2],a[3]);
    }
    if (next->opens) nft_text(t," }\n");
}

/* The kernel adds one second at full rate to the burst, so a download starts
 * faster for a moment. The rest is room for two of the largest merged
 * segments, or those could never pass at 1 Mbit/s. */
static void bucket(Text *t,char side,uint64_t group,unsigned rate)
{
    if (rate) nft_text(t,"limit %c%llu { rate over %llu bytes/second burst 131072 bytes; }\n",side,
                       (unsigned long long)group,rate*125000ULL);
}

static void members(Text *t,const Gate *next,char side)
{
    bool some=false;
    for (size_t i=0;i<next->count;i++) {
        const Pass *p=&next->rows[i];
        const unsigned char *m=p->mac;
        if (!(side=='d' ? p->down : p->up)) continue;
        nft_text(t,"%s%02x:%02x:%02x:%02x:%02x:%02x : \"%c%llu\"",some ? "," : side=='d' ?
                 "add element " OWN " down { " : "add element " OWN " up { ",
                 m[0],m[1],m[2],m[3],m[4],m[5],side,(unsigned long long)p->group);
        some=true;
    }
    if (some) nft_text(t," }\n");
}

bool gate_portal(const Gate *gate)
{
    for (size_t i=0;gate->port && i<gate->self.v4;i++) if (!memcmp(gate->self.a4[i],gate->portal,4)) return true;
    return false;
}

static void addresses(Text *t,const Gate *next,const char *set,bool grace,size_t from,size_t to)
{
    bool some=false;
    for (size_t i=from;i<to;i++) {
        const unsigned char *m=next->rows[i].mac;
        if (grace && !next->rows[i].grace) continue;
        if (!some) nft_text(t,"add element " OWN " %s { ",set);
        nft_text(t,"%s%02x:%02x:%02x:%02x:%02x:%02x",some ? "," : "",m[0],m[1],m[2],m[3],m[4],m[5]);
        some=true;
    }
    if (some) nft_text(t," }\n");
}

static bool reminds(const Gate *next)
{
    for (size_t i=0;gate_portal(next) && i<next->count;i++) if (next->rows[i].grace) return true;
    return false;
}

/* One transaction replaces the whole table. The kernel switches from the old
 * rules to the new ones at once, so there is no open or closed moment. */
size_t gate_create(const Gate *next,char *out,size_t size)
{
    Text t={out,size,0,false};
    nft_text(&t,"add table " OWN "\ndelete table " OWN "\ntable " OWN " {\n");
    size_t pass=gate_passing(next);
    bool late=opens(next);
    for (size_t i=0;i<pass;i++) {
        size_t j=0;
        while (next->rows[j].group!=next->rows[i].group) j++;
        if (j<i) continue; /* one bucket per customer */
        bucket(&t,'d',next->rows[i].group,next->rows[i].down);
        bucket(&t,'u',next->rows[i].group,next->rows[i].up);
    }
    bool notice=gate_portal(next),remind=reminds(next);
    char page[16];
    snprintf(page,sizeof page,"%u.%u.%u.%u",next->portal[0],next->portal[1],next->portal[2],next->portal[3]);
    if (notice) nft_text(&t,"map origin { typeof ip saddr . tcp sport : ip daddr; size 1024; "
        "flags dynamic,timeout; timeout 1m; }\n"
        "map asked { typeof ip saddr . udp sport . @th,64,16 : ip daddr; size 2048; "
        "flags dynamic,timeout; timeout 10s; }\n");
    /* Seen lately, first packet after a silence, being reminded, its connections
     * to the portal, and the addresses that it reaches directly. */
    if (remind) nft_text(&t,"set grace { type ether_addr; }\n"
        "set seen { type ether_addr; size %d; flags dynamic,timeout; timeout %ds; }\n"
        "set fresh { type ether_addr; size %d; flags dynamic,timeout; timeout 5s; }\n"
        "set remind { type ether_addr; size %d; flags dynamic,timeout; timeout %ds; }\n"
        "set led { typeof ip saddr . tcp sport . ip daddr; size 1024; flags dynamic,timeout; timeout 1m; }\n"
        "set beyond { typeof ip saddr . ip daddr; size 8192; flags dynamic,timeout; timeout %ds; }\n"
        "set waiting { type ether_addr; size %d; flags dynamic,timeout; timeout %ds; }\n"
        "set patient { type ether_addr; size %d; flags dynamic,timeout; timeout %ds; }\n",
        GATE_MAX,GATE_SILENCE,GATE_MAX,GATE_MAX,GATE_ASKING,GATE_BEYOND,GATE_MAX,GATE_RECOVER,GATE_MAX,GATE_PATIENCE);
    if (late) nft_text(&t,"set late { type ether_addr; }\nset open4 { type ipv4_addr; }\n"
        "set slow_up { type ether_addr; size %d; flags dynamic,timeout; timeout 1m; }\n"
        "set slow_down { type ether_addr; size %d; flags dynamic,timeout; timeout 1m; }\n",GATE_MAX,GATE_MAX);
    nft_text(&t,"set self4 { type ipv4_addr; }\nset self6 { type ipv6_addr; }\n"
        "set allowed { type ether_addr; }\n"
        "map down { type ether_addr : limit; }\nmap up { type ether_addr : limit; }\n"
        "chain upload {\n type filter hook ingress device \"%s\" priority -10; policy accept;\n",next->device);
    if (remind) nft_text(&t," ether saddr @grace ether saddr != @seen update @fresh { ether saddr }\n"
        " ether saddr @grace update @seen { ether saddr }\n"
        " ip daddr 255.255.255.255 udp dport 67 ether saddr @fresh update @remind { ether saddr } delete @fresh { ether saddr }\n");
    nft_text(&t," meta pkttype != host accept\n vlan id != 0 accept\n ether type 8021ad vlan id != 0 accept\n"
        " ether type { 8021q, 8021ad } meta protocol { 8021q, 8021ad } drop\n"
        " ip daddr @self4 accept\n ip6 daddr @self6 accept\n ip6 daddr fe80::/10 accept\n");
    /* A device may use a source port again for another address while its last use
     * is still in the maps, and an update keeps the old address. So every new
     * connection forgets the last one of its port. */
    if (notice) nft_text(&t," tcp dport 80 tcp flags & (syn | ack) == syn delete @origin { ip saddr . tcp sport : ip daddr }\n");
    if (remind) nft_text(&t," tcp dport 80 tcp flags & (syn | ack) == syn delete @led { ip saddr . tcp sport . ip daddr }\n"
        BEHIND " ether saddr != @waiting add @waiting { ether saddr } update @patient { ether saddr }\n"
        BEHIND " ether saddr @patient update @led { ip saddr . tcp sport . ip daddr }\n"
        " tcp dport 80 tcp flags & (syn | ack) == syn ether saddr @remind ip ttl " GATE_DIRECT " "
        "ip saddr . ip daddr != @beyond update @led { ip saddr . tcp sport . ip daddr }\n"
        " tcp dport 80 ip saddr . tcp sport . ip daddr @led update @origin { ip saddr . tcp sport : ip daddr } "
        "ip daddr set %s tcp dport set %u accept\n",page,next->port);
    nft_text(&t," limit name ether saddr map @up drop\n ether saddr @allowed accept\n");
    if (late) nft_text(&t," ether saddr @late ip daddr @open4 tcp dport != 80 update @slow_up "
        "{ ether saddr limit rate over %u bytes/second burst 131072 bytes } drop\n"
        " ether saddr @late ip daddr @open4 tcp dport != 80 accept\n",next->pace*125);
    /* A full map changes nothing, so the packet falls through and is dropped. */
    if (notice) nft_text(&t," ip protocol tcp tcp dport 80 update @origin { ip saddr . tcp sport : ip daddr } "
        "ip daddr set %s tcp dport set %u accept\n"
        " ip protocol udp udp dport 53 update @asked { ip saddr . udp sport . @th,64,16 : ip daddr } "
        "ip daddr set %s accept\n",page,next->port,page);
    nft_text(&t," meta protocol { ip, ip6 } drop\n}\n"
        "chain download {\n type filter hook egress device \"%s\" priority -10; policy accept;\n",next->device);
    nft_text(&t," ether daddr & 01:00:00:00:00:00 == 01:00:00:00:00:00 accept\n"
        " ether type { 8021q, 8021ad } accept\n"
        " ip saddr @self4 accept\n ip6 saddr @self6 accept\n ip6 saddr fe80::/10 accept\n"
        " limit name ether daddr map @down drop\n"
        " ether daddr @allowed accept\n");
    if (late) nft_text(&t," ether daddr @late ip saddr @open4 tcp sport != 80 update @slow_down "
        "{ ether daddr limit rate over %u bytes/second burst 131072 bytes } drop\n"
        " ether daddr @late ip saddr @open4 tcp sport != 80 accept\n",next->pace*125);
    nft_text(&t," meta protocol { ip, ip6 } drop\n}\n");
    /* After the collector, which must see the router as the sender. */
    if (notice) nft_text(&t,"chain answer {\n type filter hook egress device \"%s\" priority 10; policy accept;\n",next->device);
    /* Only an answer or its end carries a sign. While the portal waits out an old
     * connection, the kernel answers a new one from the same source port with a
     * bare ACK that still has the sign of the old answer. */
    if (remind) nft_text(&t," ip saddr %s tcp sport %u tcp flags & (fin | psh | rst) == 0 ip dscp set 0\n",page,next->port);
    if (remind) nft_text(&t," ip saddr %s tcp sport %u ip dscp %d ip dscp set 0 delete @remind { ether daddr }\n"
        " ip saddr %s tcp sport %u tcp flags & (rst | ack) == (rst | ack) tcp sequence 0 delete @remind { ether daddr }\n"
        " ip saddr %s tcp sport %u ip dscp %d ip dscp set 0 ether daddr @remind update @remind { ether daddr timeout %ds }\n",
        page,next->port,SIGN_CLOSE,page,next->port,page,next->port,SIGN_HOLD,GATE_OPEN);
    if (remind) nft_text(&t," ip saddr %s tcp sport %u tcp flags & (rst | ack) == (rst | ack) tcp sequence 0 delete @patient { ether daddr }\n"
        " ip saddr %s tcp sport %u tcp flags & (fin | psh) != 0 delete @waiting { ether daddr }\n",
        page,next->port,page,next->port);
    if (notice) nft_text(&t," ip saddr %s tcp sport %u ip saddr set ip daddr . tcp dport map @origin tcp sport set 80\n"
        " ip saddr %s udp sport 53 ip saddr set ip daddr . udp dport . @th,64,16 map @asked\n",page,next->port,page);
    if (remind) nft_text(&t," ip saddr != %s tcp sport 80 ip dscp %d ip dscp set 0 ether daddr @grace update @beyond { ip daddr . ip saddr }\n",
        page,SIGN_WAVE);
    if (notice) nft_text(&t,"}\n");
    nft_text(&t,"}\n");
    nft_text_addresses(&t,OWN,&next->self);
    addresses(&t,next,"allowed",false,0,pass);
    if (remind) addresses(&t,next,"grace",true,0,pass);
    if (late) {
        addresses(&t,next,"late",false,pass,next->count);
        open_elements(&t,next);
    }
    members(&t,next,'d');
    members(&t,next,'u');
    return nft_text_size(&t);
}

static bool ends(const char *line,const char *word)
{
    const char *at=strstr(line,word);
    return at && (!at[strlen(word)] || at[strlen(word)]==' ');
}

/* Sets that change with the traffic. Their contents are no foreign edit. */
static bool moves(const char *line)
{
    static const char *const names[]={"map origin ","map asked ","set seen ","set fresh ","set remind ","set led ","set beyond ",
        "set waiting ","set patient ","set slow_up ","set slow_down "};
    for (size_t i=0;i<sizeof names/sizeof *names;i++) if (!strncmp(line,names[i],strlen(names[i]))) return true;
    return false;
}

static size_t passes(const char *line)
{
    size_t count=0;
    while (*line) {
        line+=strspn(line," \t,={}");
        size_t n=strcspn(line," \t,={}");
        if (n==17 && line[2]==':' && line[5]==':' && line[14]==':') count++;
        line+=n;
    }
    return count;
}

/* The signature covers handles, rules and set elements in any order. It is
 * taken right after our own change, so any later difference means that
 * somebody else changed or replaced the table. The kernel must also hold both
 * chains with their verdicts and every pass, or enforcement is not claimed. */
bool gate_parse(char *listing,const Gate *gate,uint64_t *signature)
{
    size_t hooks=0,drops=0,found=0;
    bool elements=false,allowed=false,moving=false;
    *signature=0;
    for (char *line=listing,*next;line && *line;line=next) {
        next=strchr(line,'\n');
        if (next) *next++=0;
        line+=strspn(line," \t");
        if (!strncmp(line,"set ",4)) allowed=!strncmp(line,"set allowed ",12);
        if (!strncmp(line,"chain ",6) || !strncmp(line,"map ",4)) allowed=false;
        if (!strncmp(line,"set ",4) || !strncmp(line,"map ",4)) moving=moves(line);
        if (!strncmp(line,"elements = ",11)) elements=true;
        bool skip=moving && elements;
        if (allowed && elements) found+=passes(line);
        if (strchr(line,'}')) elements=false;
        if (!strncmp(line,"type filter hook ",17) && strstr(line,gate->device)) hooks++;
        if (ends(line," drop")) drops++;
        if (!skip) *signature+=nft_digest(line);
    }
    return hooks==(gate_portal(gate) ? 3u : 2u) && drops==(opens(gate) ? 7u : 5u) && found==gate_passing(gate);
}

/* True if any chain is attached to an interface other than the given one. */
bool gate_foreign(const char *listing,const char *device)
{
    size_t n=strlen(device);
    for (const char *at=listing;(at=strstr(at," device "));) {
        at+=8;
        at+=strspn(at,"\"{ ");
        if (strncmp(at,device,n) || !strchr("\" ,;",at[n])) return true;
    }
    return false;
}

static char listing[NFT_TEXT];
static Gate next;

bool gate_remove(void) { return nft_remove(OWN); }

void gate_adopt(const Gate *gate)
{
    if (nft_list(OWN,listing) && gate_foreign(listing,gate->device)) (void)gate_remove();
}

static int64_t seconds(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC,&now) ? 0 : now.tv_sec;
}

/* A failure at any point leaves the previous rules in the kernel. */
static enum GateResult install(Gate *g,const GateRequest *r)
{
    next=*g;
    if (r) {
        next.count=r->count;
        memcpy(next.rows,r->rows,r->count*sizeof *r->rows);
    }
    next.valid=g->valid=false;
    if (!nft_interface(next.device) || !nft_addresses(&next.self)) return GATE_FAILED;
    next.index=if_nametoindex(next.device);
    size_t length=gate_create(&next,listing,sizeof listing);
    if (!nft_apply(listing,length) || if_nametoindex(next.device)!=next.index ||
        !nft_list(OWN,listing) || !gate_parse(listing,&next,&next.signature) ||
        !nft_path(&next.offload)) return GATE_FAILED;
    next.valid=true;
    next.listed=seconds();
    *g=next;
    return GATE_OK;
}

static enum GateResult check(Gate *g)
{
    if (!g->valid || if_nametoindex(g->device)!=g->index) return GATE_LOST;
    Addresses self;
    if (!nft_addresses(&self)) return GATE_FAILED;
    /* A new router address must stay reachable for blocked customers too. */
    if (memcmp(&self,&g->self,sizeof self)) return install(g,NULL);
    int64_t now=seconds();
    if (now-g->listed<GATE_VERIFY) return GATE_OK;
    uint64_t signature;
    if (!nft_list(OWN,listing) || !gate_parse(listing,g,&signature) ||
        signature!=g->signature) return GATE_LOST;
    if (!nft_path(&g->offload)) return GATE_FAILED;
    g->listed=now;
    return GATE_OK;
}

/* Only the addresses change most of the time. Then the rules stay, and with them
 * what they know about each connection. */
void gate_open(Gate *g,const OpenRequest *r,GateReply *reply)
{
    bool light=g->pace==r->pace;
    next=*g;
    next.pace=r->pace;
    next.opens=r->count;
    memset(next.open,0,sizeof next.open);
    memcpy(next.open,r->to,r->count*sizeof *r->to);
    reply->result=GATE_OK;
    if (!g->valid || !opens(&next)) {
        bool shut=g->valid && opens(g);
        *g=next;
        if (shut) reply->result=install(g,NULL);
    } else if (!light || !opens(g)) {
        *g=next;
        reply->result=install(g,NULL);
    } else {
        Text t={listing,sizeof listing,0,false};
        nft_text(&t,"flush set " OWN " open4\n");
        open_elements(&t,&next);
        bool ok=nft_apply(listing,nft_text_size(&t)) && if_nametoindex(next.device)==next.index &&
            nft_list(OWN,listing) && gate_parse(listing,&next,&next.signature);
        next.listed=seconds();
        *g=next;
        if (!ok) reply->result=install(g,NULL);
    }
    if (reply->result) g->valid=false;
    reply->offload=g->valid && g->offload;
}

void gate_request(Gate *g,const GateRequest *r,GateReply *reply)
{
    reply->result=r->op==GATE_SET ? install(g,r) : check(g);
    if (reply->result) g->valid=false;
    reply->offload=g->valid && g->offload;
}
