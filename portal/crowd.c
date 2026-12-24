#include "crowd.h"
#include <string.h>

typedef struct {
    bool used;
    uint32_t peer;
    int64_t last,open; /* last request, end of the time after a page */
    int next;
    struct { bool waits; uint32_t kind; int64_t at; } asked[CROWD_CHECKS];
} Router;
static Router routers[CROWD_ROUTERS];

static Router *find(uint32_t peer,int64_t now)
{
    Router *r=routers;
    for (Router *p=routers;p<routers+CROWD_ROUTERS;p++) {
        if (p->used && p->peer==peer) { p->last=now; return p; }
        if (r->used && (!p->used || p->last<r->last)) r=p;
    }
    *r=(Router){.used=true,.peer=peer,.last=now};
    return r;
}

void crowd_closed(uint32_t peer,int64_t now) { find(peer,now)->open=now+AFTER_PAGE; }
void crowd_forget(void) { memset(routers,0,sizeof routers); }

bool crowd_passes(uint32_t peer,uint32_t kind,bool single,int64_t now)
{
    Router *r=find(peer,now);
    bool open=now<r->open,again=false;
    int newest=-1,late=-1;
    for (int i=0;i<CROWD_CHECKS;i++) {
        if (!r->asked[i].waits || r->asked[i].kind!=kind) continue;
        int64_t age=now-r->asked[i].at;
        if (age>LAST) { r->asked[i].waits=false; continue; }
        if (age<SAME) again=true;
        if (age>=LATE && (late<0 || r->asked[i].at<r->asked[late].at)) late=i;
        if (newest<0 || r->asked[i].at>=r->asked[newest].at) newest=i;
    }
    /* The phone that asks now is most likely the one that had the page, or
     * the one that waited longest. It waits no more. */
    int served=open ? newest : late;
    if (served>=0) r->asked[served].waits=false;
    if (open || late>=0) return true;
    if (single && again) return false;
    r->asked[r->next].waits=true;
    r->asked[r->next].kind=kind;
    r->asked[r->next].at=now;
    r->next=(r->next+1)%CROWD_CHECKS;
    return false;
}
