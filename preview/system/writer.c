/* policy/payment_worker.c without its loop: requests come one by one. */
#define main writer_main
#include "policy/payment_worker.c"
#undef main
#include "demo.h"

static Writer desk;

size_t writer_request(unsigned char *in,size_t n,unsigned char *out)
{
    memset(out,0,OUTPUT);
    return n && n<=INPUT ? dispatch(&desk,in,n,out) : 0;
}

void writer_idle(void) { idle(&desk); }

bool writer_boot(void)
{
    char *names[]={"br-lan","br-customers","-"};
    umask(0077);
    if (state_lock(DEMO_STATE)<0) return false;
    status_links(&desk.links,names);
    (void)backups_settle();
    desk.runtime=DEMO_RUN;
    return load_verifier(&desk.service.verifier) && open_ledger(&desk);
}
