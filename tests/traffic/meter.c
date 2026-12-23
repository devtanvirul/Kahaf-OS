#define _GNU_SOURCE
#include "../../traffic/meter.h"
#include "../../policy/traffic_state.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static char text[NFT_TEXT];

/* What nft may ever receive from this program. */
static void harmless(const char *input)
{
    const char *bad[]={"drop","reject","queue","mark","nat","redirect","jump","goto","masquerade",
        "dup","fwd","notrack","limit","flowtable","ruleset","inet","fw4","include","define","\\"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(!strstr(input,bad[i]));
    for (const char *line=input;(line=strstr(line,"table "));line++)
        assert(!strncmp(line,"table netdev kahaf_usage",24));
}

static bool parse(const char *listing,const MeterTable *t,Reading *rows,uint64_t *sum)
{
    static char copy[4096];
    assert(strlen(listing)<sizeof copy);
    strcpy(copy,listing);
    return meter_parse(copy,t,rows,sum);
}

int main(int argc,char **argv)
{
    assert(argc==2);
    static MeterRequest r;
    r=(MeterRequest){METER_RESET,2,{{1,{2,0xab,0,0,0,1},{0}},{2,{2,0xab,0,0,0,2},{0}}}};
    size_t size=offsetof(MeterRequest,rows)+2*sizeof(Station);
    assert(meter_valid(&r,size) && !meter_valid(&r,size-1) && !meter_valid(&r,size+1) && !meter_valid(&r,3));
    r.op=4; assert(!meter_valid(&r,size)); r.op=0; assert(!meter_valid(&r,size));
    r.op=METER_READ; assert(!meter_valid(&r,size)); r.op=METER_SET;
    r.count=METER_MAX+1; assert(!meter_valid(&r,sizeof r)); r.count=2;
    r.rows[1].key=1; assert(!meter_valid(&r,size));
    r.rows[1].key=0; assert(!meter_valid(&r,size));
    r.rows[1].key=UINT64_MAX; assert(!meter_valid(&r,size)); r.rows[1].key=2;
    r.rows[1].mac[5]=1; assert(!meter_valid(&r,size)); r.rows[1].mac[5]=2;
    r.rows[1].mac[0]=3; assert(!meter_valid(&r,size));
    memset(r.rows[1].mac,0,6); assert(!meter_valid(&r,size));
    puts("PASS privileged request limits, duplicates and unusable addresses");

    static MeterTable a,b;
    strcpy(a.device,"br-customer");
    a.count=METER_MAX;
    a.self.v4=a.self.v6=NFT_ADDRESSES;
    memset(a.self.a4,255,sizeof a.self.a4);
    memset(a.self.a6,255,sizeof a.self.a6);
    for (int i=0;i<METER_MAX;i++) a.rows[i]=(Station){INT64_MAX-(uint64_t)i,{2,0,0,(unsigned char)(i>>8),(unsigned char)i,1},{0}};
    size_t n=meter_create(&a,text,sizeof text);
    assert(n<sizeof text && strlen(text)==n);
    harmless(text);
    assert(meter_create(&a,text,1000)==1000); /* reported as full, never used */
    b=a;
    b.self.v4=1;
    for (int i=0;i<METER_MAX;i++) b.rows[i].key=(uint64_t)i+1;
    n=meter_change(&a,&b,text,sizeof text);
    assert(n<sizeof text);
    harmless(text);
    assert(!meter_change(&a,&a,text,sizeof text));
    puts("PASS largest table fits, uses only our own table and no other verdict");

    MeterTable t={.count=1,.rows={{7,{2,0,0,0,0,1},{0}}}};
    Reading row[1];
    uint64_t sum,again;
    const char *good="table netdev kahaf_usage { # handle 2\n\tcounter u7 { # handle 3\n\t\tpackets 2 bytes 300\n\t}\n"
        "\tcounter d7 { # handle 4\n\t\tpackets 3 bytes 1042\n\t}\n\tmap up {\n\t\telements = { a : \"u7\",\n\t\t b : \"u8\" }\n\t}\n}\n";
    assert(parse(good,&t,row,&sum) && row[0].up==300 && row[0].down==1000);
    const char *moved="table netdev kahaf_usage { # handle 2\n\tcounter u7 { # handle 3\n\t\tpackets 9 bytes 900\n\t}\n"
        "\tcounter d7 { # handle 4\n\t\tpackets 3 bytes 1042\n\t}\n\tmap up {\n\t\telements = { b : \"u8\", a : \"u7\" }\n\t}\n}\n";
    assert(parse(moved,&t,row,&again) && again==sum && row[0].up==900);
    const char *other="table netdev kahaf_usage { # handle 9\n\tcounter u7 { # handle 3\n\t\tpackets 2 bytes 300\n\t}\n"
        "\tcounter d7 { # handle 4\n\t\tpackets 3 bytes 1042\n\t}\n}\n";
    assert(parse(other,&t,row,&again) && again!=sum);
    const char *bad[]={"","counter u7 {\npackets 1 bytes 1\n}\n","counter d7 {\npackets 1 bytes 13\n}\ncounter u7 {\npackets 0 bytes 0\n}\n",
        "counter u7 {\npackets 1 bytes 1\n}\ncounter u7 {\npackets 1 bytes 1\n}\n","counter u8 {\npackets 1 bytes 1\n}\n",
        "packets 1 bytes 1\n","counter u7 {\npackets 1 bytes 99999999999999999999\n}\n","counter u7 {\npackets 1 bytes 1x\n}\n",
        "counter u7 {\ncounter d7 {\npackets 1 bytes 1\n","counter u7 {\npackets 1"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(!parse(bad[i],&t,row,&again));
    char flow[]="table inet fw4 {\n\tflowtable ft {\n",none[]="table inet flowtable {\n}\n",empty[]="";
    assert(nft_offload(flow) && !nft_offload(none) && !nft_offload(empty));
    assert(!nft_interface("lo") && !nft_interface("") && !nft_interface("../x") && !nft_interface("a b"));
    puts("PASS counter listing, change detection and malformed output");

    struct timespec now;
    assert(!clock_gettime(CLOCK_BOOTTIME,&now));
    TrafficState s={now.tv_sec,1798740000,TRAFFIC_RECORDING,3,1,0},out;
    char path[128];
    snprintf(path,sizeof path,"%s/traffic.state",argv[1]);
    traffic_state_read(argv[1],&out);
    assert(out.mode==TRAFFIC_OFF);
    assert(traffic_state_write(argv[1],&s));
    traffic_state_read(argv[1],&out);
    assert(!memcmp(&s,&out,sizeof s));
    s.beat-=TRAFFIC_STALE+1;
    assert(traffic_state_write(argv[1],&s));
    traffic_state_read(argv[1],&out);
    assert(out.mode==TRAFFIC_OFF && !out.recording);
    s.beat=now.tv_sec;
    assert(traffic_state_write(argv[1],&s) && !chmod(path,0644));
    traffic_state_read(argv[1],&out);
    assert(out.mode==TRAFFIC_OFF);
    traffic_state_clear(argv[1]);
    assert(access(path,F_OK));
    puts("PASS collector state is private and expires");
    return 0;
}
