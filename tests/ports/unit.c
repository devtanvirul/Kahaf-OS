#define _GNU_SOURCE
#include "../../ports/rules.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static char text[NFT_TEXT];

/* As nft of OpenWrt 25.12 prints it, also with a set that needs two lines. */
static const char shown[]=
"table netdev kahaf_ports { # handle 1\n"
"\tset dhcp { # handle 3\n\t\ttypeof iifname . ether saddr . ip saddr\n\t\tsize 64\n\t\tflags dynamic,timeout\n\t\ttimeout 1m\n"
"\t\telements = { \"lan2\" . 02:aa:bb:cc:dd:ee . 192.168.0.50 expires 29s500ms,\n"
"\t\t\t     \"phy0-ap1\" . 02:aa:bb:cc:dd:01 . 10.0.0.1 timeout 1m expires 3s }\n\t}\n"
"\tset six { # handle 4\n\t\ttypeof iifname . ether saddr\n\t\telements = { \"lan2\" . 02:aa:bb:cc:dd:ee expires 9s }\n\t}\n"
"\tset claim { # handle 5\n\t\ttypeof iifname . ether saddr . arp saddr ip\n\t}\n"
"\tchain enter { # handle 1\n\t\ttype filter hook ingress devices = { lan2, phy0-ap1 } priority -20; policy accept;\n"
"\t\tvlan id != 0 accept # handle 6\n"
"\t\tudp dport 68 update @dhcp { iifname . ether saddr . ip saddr } drop # handle 7\n"
"\t\ticmpv6 type 134 update @six { iifname . ether saddr } drop # handle 8\n"
"\t\tmeta protocol 0x86dd udp sport 547 udp dport 546 update @six { iifname . ether saddr } drop # handle 9\n"
"\t\tarp saddr ip 10.66.0.1 ether saddr != 02:00:00:00:00:01 update @claim { iifname . ether saddr . arp saddr ip } drop # handle 10\n\t}\n}\n";

static bool parse(const char *listing,const Ports *p,ForeignState *s)
{
    strcpy(text,listing);
    return ports_parse(text,p,1000,s);
}

static void without(const Ports *p,const char *part,const char *instead)
{
    static char changed[sizeof shown+64];
    ForeignState s={0};
    const char *at=strstr(shown,part);
    assert(at);
    snprintf(changed,sizeof changed,"%.*s%s%s",(int)(at-shown),shown,instead,at+strlen(part));
    assert(!parse(changed,p,&s));
}

static void rules(void)
{
    Ports p={.count=2,.own=1,.address={{10,66,0,1}},.mac={2,0,0,0,0,1},.block=true,
             .rows={{"lan2",4,1},{"phy0-ap1",7,2}}};
    size_t n=ports_create(&p,text,sizeof text);
    assert(n && n<sizeof text && strstr(text,"devices = { \"lan2\", \"phy0-ap1\" } priority -20;"));
    assert(strstr(text,"arp saddr ip 10.66.0.1 ether saddr != 02:00:00:00:00:01") && strstr(text,"} drop\n"));
    p.block=false;
    ports_create(&p,text,sizeof text);
    assert(!strstr(text,"drop"));
    assert(ports_create(&p,text,64)==64);
    p.block=true;
    ForeignState s={0};
    assert(parse(shown,&p,&s) && s.count==3);
    assert(s.rows[0].kind==FOREIGN_IPV6 && s.rows[0].via==1 && !strcmp(s.rows[0].port,"lan2") && !s.rows[0].address[0]);
    assert(s.rows[1].kind==FOREIGN_DHCP && s.rows[1].via==2 && !strcmp(s.rows[1].port,"phy0-ap1") && s.rows[1].last==1000);
    assert(!memcmp(s.rows[2].mac,"\x02\xaa\xbb\xcc\xdd\xee",6) && !memcmp(s.rows[2].address,"\xc0\xa8\0\x32",4));
    /* The same device again moves up and takes no second row. */
    assert(parse(shown,&p,&s) && s.count==3);
    without(&p," drop # handle 8"," # handle 8");
    without(&p,"\t\tudp dport 68 update @dhcp { iifname . ether saddr . ip saddr } drop # handle 7\n","");
    without(&p,"{ lan2, phy0-ap1 }","{ lan2 }");
    without(&p,"type filter hook ingress","type nothing");
    assert(!parse("",&p,&(ForeignState){0}));
    p.block=false;
    assert(!parse(shown,&p,&s));
    ForeignRow row={.kind=FOREIGN_DHCP,.mac={2}};
    for (int i=0;i<20;i++) { row.mac[5]=(unsigned char)i; row.last=i; ports_note(&s,&row); }
    assert(s.count==FOREIGN_MAX && s.rows[0].last==19 && s.rows[FOREIGN_MAX-1].last==20-FOREIGN_MAX);
    puts("PASS rules for the ports, their listing and what they caught");
}

static void state(const char *dir)
{
    char name[256];
    struct timespec now;
    clock_gettime(CLOCK_BOOTTIME,&now);
    ForeignState s={.beat=now.tv_sec,.mode=FOREIGN_BLOCKED,.count=1,.rows={{.last=now.tv_sec,.mac={2},.kind=FOREIGN_DHCP,.via=1,.port="lan2"}}},r;
    assert(foreign_write(dir,&s));
    foreign_read(dir,&r);
    assert(!memcmp(&s,&r,sizeof s));
    ForeignState bad[]={s,s,s,s,s,s};
    bad[0].beat-=FOREIGN_STALE+1;
    bad[1].beat+=60;
    bad[2].mode=9;
    bad[3].count=FOREIGN_MAX+1;
    bad[4].rows[0].kind=0;
    memset(bad[5].rows[0].port,'x',sizeof bad[5].rows[0].port);
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        assert(foreign_write(dir,&bad[i]));
        foreign_read(dir,&r);
        assert(r.mode==FOREIGN_OFF && !r.count);
    }
    assert(foreign_write(dir,&s));
    snprintf(name,sizeof name,"%s/ports.state",dir);
    assert(!chmod(name,0644));
    foreign_read(dir,&r);
    assert(!r.mode);
    foreign_clear(dir);
    assert(access(name,F_OK));
    foreign_read(dir,&r);
    assert(!r.mode);
    puts("PASS state for the panel, also stale, damaged and missing");
}

int main(int argc,char **argv)
{
    assert(argc==2);
    rules();
    state(argv[1]);
}
