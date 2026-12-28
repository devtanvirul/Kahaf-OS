#define _GNU_SOURCE
#include "../../enforce/share.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static char text[NFT_TEXT];
static Pass rows[GATE_MAX];
static Lane lanes[GATE_MAX];

static size_t times(const char *part)
{
    size_t n=0;
    for (const char *at=text;(at=strstr(at,part));at++) n++;
    return n;
}

int main(void)
{
    Share s={.device="br-customer",.line="pppoe-wan",.down=20,.up=10};
    rows[0]=(Pass){1,7,0,0,{2,0,0,0,0,1},{0},0,1,0};
    rows[1]=(Pass){2,9,0,0,{2,0,0,0,0,2},{0},0,0,0};
    rows[2]=(Pass){3,7,0,0,{2,0,0,0,0,3},{0},0,1,0};
    size_t used=share_lanes(rows,3,lanes);
    assert(used==2 && lanes[0].group==7 && lanes[0].priority==1 && lanes[1].group==9);
    size_t n=share_rules(&s,rows,3,lanes,used,text,sizeof text);
    assert(n && n<sizeof text);
    /* Two devices of one customer have one class. Nothing is ever dropped. */
    assert(strstr(text,"add element netdev kahaf_share down { 02:00:00:00:00:01 : 4b41:1,02:00:00:00:00:02 : 4b41:2,"
        "02:00:00:00:00:03 : 4b41:1 }\n"));
    assert(strstr(text," up { 02:00:00:00:00:01 : 0x4b410001,"));
    assert(strstr(text," lane { 0x4b410001 : 4b41:1,0x4b410002 : 4b41:2 }\n"));
    assert(!strstr(text,"drop") && !strstr(text,"kahaf_policy") && times("policy accept")==3);
    s.line[0]=0;
    share_rules(&s,rows,3,lanes,used,text,sizeof text);
    assert(times("policy accept")==1 && !strstr(text,"mark"));
    s.down=0;
    share_rules(&s,rows,3,lanes,used,text,sizeof text);
    assert(!times("policy accept") && !strstr(text,"element"));

    share_queue("wan",20,lanes,2,text,sizeof text);
    assert(strstr(text,"qdisc add dev wan root handle 4b41: htb default 0 direct_qlen 1000\n") &&
        strstr(text,"classid 4b41:ff00 htb rate 20000kbit") &&
        strstr(text,"classid 4b41:1 htb rate 5000kbit ceil 20000kbit cburst 8200b prio 0 ") &&
        strstr(text,"classid 4b41:2 htb rate 5000kbit ceil 20000kbit cburst 8200b prio 3 "));
    share_queue("wan",1,lanes,0,text,sizeof text);
    assert(times("\n")==2);

    /* The largest network still fits, and its classes stay below the shared one. */
    for (size_t i=0;i<GATE_MAX;i++)
        rows[i]=(Pass){i+1,i+1,0,0,{2,0,0,0,(unsigned char)(i>>8),(unsigned char)i},{0},0,2,0};
    used=share_lanes(rows,GATE_MAX,lanes);
    assert(used==GATE_MAX && GATE_MAX<0xff00);
    s=(Share){.device="br-customer",.line="pppoe-wan",.down=1,.up=1};
    assert(share_rules(&s,rows,GATE_MAX,lanes,used,text,sizeof text)<sizeof text);
    assert(share_queue("br-customer",1,lanes,used,text,sizeof text)<sizeof text && strstr(text,"rate 1kbit") && strstr(text,"prio 6"));
    assert(share_leaves("br-customer",used,text,sizeof text)<sizeof text && times("\n")==GATE_MAX);
    assert(share_rules(&s,rows,GATE_MAX,lanes,used,text,100)==100);

    assert(!share_root("") && !share_root("qdisc noqueue 0: root refcnt 2 \n") &&
        !share_root("qdisc mq 0: root \nqdisc fq_codel 0: parent :1 limit 10240p\n"));
    assert(share_root("qdisc htb 4b41: root refcnt 2 r2q 10 default 0 direct_packets_stat 0 direct_qlen 1000\n")==1);
    assert(share_root("qdisc htb 4b41: root refcnt 2 r2q 10 default 0\nqdisc fq_codel 8001: parent 4b41:1\n")==1);
    assert(share_root("qdisc cake 8003: root refcnt 2 bandwidth 90Mbit\n")==-1 && share_root("qdisc htb 1: root \n")==-1);

    char line[16];
    const char *head="Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n";
    snprintf(text,sizeof text,"%s%s",head,"lan\t0001A8C0\t00000000\t0001\t0\t0\t0\t00FFFFFF\t0\t0\t0\n"
        "usb0\t00000000\t0108A8C0\t0003\t0\t0\t20\t00000000\t0\t0\t0\n"
        "pppoe-wan\t00000000\t00000000\t0001\t0\t0\t10\t00000000\t0\t0\t0\n"
        "dead\t00000000\t00000000\t0000\t0\t0\t1\t00000000\t0\t0\t0\n");
    assert(share_line(text,line) && !strcmp(line,"pppoe-wan"));
    assert(!share_line(head,line) && !line[0]);
    puts("PASS shared line: classes, marks, priorities, largest network, foreign queues and default route");
    return 0;
}
