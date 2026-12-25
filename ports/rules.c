#define _GNU_SOURCE
/* The rules on the ports of the customer network:
 *   table netdev kahaf_ports
 *
 * A customer router that is connected LAN to LAN, but still has its own DHCP
 * server on, answers the phones of everybody on this network. Whoever takes its
 * answer has an address such as 192.168.0.x, that router as gateway, and no
 * internet. The bridge would carry these answers from port to port without the
 * firewall ever seeing them, so they are dropped where they enter: at the
 * socket or the Wi-Fi network itself. Three kinds of packet are only for the
 * router to send there:
 *   an address from a DHCP server (UDP to port 68)
 *   an IPv6 router advertisement or DHCPv6 answer
 *   ARP that claims an address of this router on the customer network
 * Everything else passes, and so do frames of another VLAN. A set keeps who
 * sent such a packet, so that the panel can name the device. */
#include "rules.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>

/* Longer than the time between two readings in main.c. */
#define SET(name,key) "set " name " { typeof meta iifname . ether saddr" key "; size 64; flags dynamic,timeout; timeout 1m; }\n"

size_t ports_create(const Ports *p,char *out,size_t size)
{
    Text t={out,size,0,false};
    const char *drop=p->block ? " drop" : "";
    const unsigned char *m=p->mac;
    nft_text(&t,"add table " PORTS_TABLE "\ndelete table " PORTS_TABLE "\ntable " PORTS_TABLE " {\n"
        SET("dhcp"," . ip saddr") SET("six","") SET("claim"," . arp saddr ip")
        "chain enter {\n type filter hook ingress devices = {");
    for (size_t i=0;i<p->count;i++) nft_text(&t,"%s \"%s\"",i ? "," : "",p->rows[i].name);
    nft_text(&t," } priority -20; policy accept;\n vlan id != 0 accept\n ether type 8021ad vlan id != 0 accept\n"
        " meta protocol ip udp dport 68 update @dhcp { meta iifname . ether saddr . ip saddr }%s\n"
        " meta protocol ip6 icmpv6 type nd-router-advert update @six { meta iifname . ether saddr }%s\n"
        " meta protocol ip6 udp sport 547 udp dport 546 update @six { meta iifname . ether saddr }%s\n",drop,drop,drop);
    for (size_t i=0;i<p->own;i++) {
        const unsigned char *a=p->address[i];
        nft_text(&t," arp saddr ip %u.%u.%u.%u ether saddr != %02x:%02x:%02x:%02x:%02x:%02x"
            " update @claim { meta iifname . ether saddr . arp saddr ip }%s\n",a[0],a[1],a[2],a[3],m[0],m[1],m[2],m[3],m[4],m[5],drop);
    }
    nft_text(&t,"}\n}\n");
    return nft_text_size(&t);
}

void ports_note(ForeignState *state,const ForeignRow *row)
{
    size_t at=0;
    while (at<state->count && (state->rows[at].kind!=row->kind || memcmp(state->rows[at].mac,row->mac,6))) at++;
    if (at==FOREIGN_MAX) at--;                 /* The last one is the oldest. */
    else if (at==state->count) state->count++;
    memmove(state->rows+1,state->rows,at*sizeof *state->rows);
    state->rows[0]=*row;
}

/* "port" . mac [. address] with a rest that does not matter */
static bool element(const char *text,enum ForeignKind kind,const Ports *p,int64_t now,ForeignRow *row)
{
    char port[17],address[17]="";
    unsigned m[6];
    int n=sscanf(text," \"%16[^\"]\" . %2x:%2x:%2x:%2x:%2x:%2x . %16[0-9.]",port,m,m+1,m+2,m+3,m+4,m+5,address);
    *row=(ForeignRow){.last=now,.kind=(unsigned char)kind};
    if (n!=(kind==FOREIGN_IPV6 ? 7 : 8) || strlen(port)>FOREIGN_PORT ||
        (kind!=FOREIGN_IPV6 && inet_pton(AF_INET,address,row->address)!=1)) return false;
    memcpy(row->port,port,strlen(port)+1);
    for (int i=0;i<6;i++) row->mac[i]=(unsigned char)m[i];
    for (size_t i=0;i<p->count;i++) if (!strcmp(port,p->rows[i].name)) row->via=p->rows[i].via;
    return true;
}

bool ports_parse(char *listing,const Ports *p,int64_t now,ForeignState *state)
{
    enum ForeignKind kind=0;
    size_t hooks=0,rules=0,ports=0;
    bool elements=false;
    for (char *line=listing,*next;line && *line;line=next) {
        next=strchr(line,'\n');
        if (next) *next++=0;
        line+=strspn(line," \t");
        if (!strncmp(line,"set ",4)) kind=!strncmp(line,"set dhcp ",9) ? FOREIGN_DHCP : !strncmp(line,"set six ",8) ? FOREIGN_IPV6 : FOREIGN_ADDRESS;
        if (!strncmp(line,"chain ",6)) kind=0;
        if (!strncmp(line,"type filter hook ingress ",25)) {
            hooks++;
            char *names=strstr(line,"device"),*end=strstr(line," priority ");
            if (!names || !end) return false;
            *end=0;
            names+=strcspn(names," ");
            for (char *part=strtok(names," ,{}=\"");part;part=strtok(NULL," ,{}=\""))
                for (size_t i=0;i<p->count;i++) ports+=!strcmp(part,p->rows[i].name);
            continue;
        }
        char *update=strstr(line," update @");
        if (update) {
            char *drop=strstr(update,"} drop");
            if (p->block==!!drop) rules++;
        }
        if (!strncmp(line,"elements = {",12) && kind) { elements=true; line+=12; }
        if (!elements) continue;
        bool last=strchr(line,'}');
        for (char *part=strtok(line,",}");part;part=strtok(NULL,",}")) {
            ForeignRow row;
            if (element(part,kind,p,now,&row)) ports_note(state,&row);
        }
        if (last) elements=false;
    }
    return hooks==1 && ports==p->count && rules==3+p->own;
}
