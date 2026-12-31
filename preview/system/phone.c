/* portal/portal.c without its listener: one connection at a time. */
#define main portal_main
#include "portal/portal.c"
#undef main
#include "demo.h"

static void ready(void)
{
    portal.interface="br-customers";
    portal.other="br-lan";
    portal.address="10.66.0.1";
    portal.leases=DEMO_LEASES;
    portal.state=DEMO_STATE;
    portal.index=NET_CUSTOMER;
    portal.port=8080;
    portal.ip=0x0a420001;
    snprintf(portal.host,sizeof portal.host,"10.66.0.1:8080");
}

char *phone_request(uint32_t peer,const char *raw,size_t n,size_t *size)
{
    static Client c;
    ready();
    phone_sign(0);
    *size=0;
    if (!n || n>=sizeof c.in) return NULL;
    c=(Client){.fd=socket(AF_INET,SOCK_STREAM,0),.peer=peer,.opened=ticks()};
    memcpy(c.in,raw,n);
    c.used=n;
    static char copy[sizeof c.in];
    memcpy(copy,c.in,n);
    Ask ask;
    int status=http_head(copy,n,portal.host,&ask);
    if (status && (status!=200 || n>=ask.head+ask.body)) answer(&c,status,&ask);
    close(c.fd);
    *size=c.size;
    return c.out;
}

int phone_access(uint32_t peer)
{
    ready();
    return (int)access_now(peer);
}

bool phone_texts(sqlite3 *db,const char *head)
{
    PortalSettings now,mine;
    if (!head) return !portal_init(db);
    if (portal_settings_read(db,&now)) return false;
    const char *rest=now.data;
    for (int i=0;i<3;i++) if (!(rest=strchr(rest,31))) return false; else rest++;
    mine.revision=now.revision;
    snprintf(mine.data,sizeof mine.data,"%s%s",head,rest);
    return !portal_settings_save(db,&mine);
}
