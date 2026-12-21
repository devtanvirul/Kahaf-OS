/* Disposable OpenWrt lab only. The isolated launcher controls the directory,
 * producer epochs, clock signal and immutable registry decisions. */
#define _GNU_SOURCE
#include "../../policy/monitor.h"
#include "../../policy/source.h"
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static bool authority(uint64_t *gen,uint32_t *pid,uint64_t *start)
{
    FILE *f=fopen("active","r");
    if (!f) return false;
    char recorded[37],current[37],extra;
    FILE *boot=fopen("/proc/sys/kernel/random/boot_id","r");
    bool ok=boot && fscanf(boot,"%36s",current)==1 && strlen(current)==36 &&
        fscanf(f,"%" SCNu64 " %" SCNu32 " %" SCNu64 " %36s %c",
               gen,pid,start,recorded,&extra)==4 && !strcmp(recorded,current);
    if (boot) fclose(boot);
    fclose(f);
    return ok;
}

static bool allowed(const char *mac)
{
    FILE *f=fopen("/decisions","r");
    if (!f) return false;
    char stage[16],id[18],mode[16];
    bool allow=false;
    while (fscanf(f,"%15s %17s %15s",stage,id,mode)==3) {
        if (!strcmp(stage,"renewed") && !strcmp(mac,id))
            allow=!strcmp(mode,"allow") || !strcmp(mode,"grace");
    }
    fclose(f);
    return allow;
}

static bool reconcile(LeaseMonitor *m)
{
    uint64_t gen=0,verify=0,start=0,again=0;
    uint32_t pid=0,other=0;
    bool active=authority(&gen,&pid,&start) && source_process(pid,start);
    LeaseSource src={0};
    FILE *input=active?source_open(&src,gen):NULL;
    time_t now=time(NULL);
    bool synced=now>0 && !access("synchronized",F_OK);
    monitor_read(m,input,0x0a5a0301u,gen,pid,active,now>0?(uint64_t)now:0,synced);
    if (!source_finish(&src) || !authority(&verify,&other,&again) || verify!=gen ||
        other!=pid || start!=again || !source_process(pid,start) || access("synchronized",F_OK))
        m->table.count=0;

    FILE *out=popen("nft -f -","w");
    if (!out) return false;
    fputs("flush set inet kahaf_shared send4\nflush set inet kahaf_shared recv4\n",out);
    for (size_t i=0;i<m->table.count;i++) {
        const Lease *l=&m->table.items[i];
        if (l->conflict) continue;
        char mac[18];
        const uint8_t *b=l->mac;
        snprintf(mac,sizeof mac,"%02x:%02x:%02x:%02x:%02x:%02x",b[0],b[1],b[2],b[3],b[4],b[5]);
        if (!allowed(mac)) continue;
        uint64_t ttl=l->expires-(uint64_t)now;
        if (ttl>4) ttl=4; /* Kernel revocation even when the reader is killed. */
        unsigned last=l->address&255;
        fprintf(out,"add element inet kahaf_shared send4 { %s . 10.90.3.%u timeout %" PRIu64 "s }\n",mac,last,ttl);
        fprintf(out,"add element inet kahaf_shared recv4 { 10.90.3.%u timeout %" PRIu64 "s }\n",last,ttl);
    }
    return pclose(out)==0;
}

int main(void)
{
    struct stat st;
    if (chdir("/tmp/lease-lab") || stat(".",&st) || st.st_uid || (st.st_mode&0077)) return 1;
    LeaseMonitor monitor={0};
    for (;;) {
        if (!reconcile(&monitor)) return 1;
        sleep(1);
    }
}
