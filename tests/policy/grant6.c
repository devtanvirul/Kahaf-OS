/* Only the private VM's trusted station inventory supplies bindings.
 * Validate ownership across ALL rows before filtering by billing status. */
#include "../../policy/ownership6.h"
#include <arpa/inet.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int eligible(const char *mac)
{
    FILE *f=fopen("decisions","r");
    if (!f) return 0;
    char stage[16],id[18],access[16];
    int matches=0,allow=0;
    while (fscanf(f,"%15s %17s %15s",stage,id,access)==3) {
        if (strcmp(stage,"renewed") || strcmp(mac,id)) continue;
        matches++;
        allow=!strcmp(access,"allow") || !strcmp(access,"grace");
    }
    fclose(f);
    return matches==1 && allow;
}

int main(int argc,char **argv)
{
    const uint8_t prefix[8]={0xfd,0x90,0,3};
    Binding6 rows[8]={0};
    unsigned link;
    char tail;
    if (argc!=2 || sscanf(argv[1],"%u%c",&link,&tail)!=1 || !link) return 1;
    time_t clock=time(NULL);
    if (clock<=0) return 1;
    uint64_t now=(uint64_t)clock;
    size_t count=0;
    char line[128];
    while (fgets(line,sizeof line,stdin)) {
        unsigned station;
        uint64_t expires;
        char address[INET6_ADDRSTRLEN];
        if (count==8 || !strchr(line,'\n') ||
            sscanf(line,"%u %45s %" SCNu64 " %c",&station,address,&expires,&tail)!=3 ||
            (station!=2 && station!=3 && station!=4 && station!=6) ||
            !expires || expires>now+86400) return 1;
        Binding6 *r=&rows[count++];
        if (inet_pton(AF_INET6,address,r->address)!=1) return 1;
        r->station[0]=2;
        r->station[5]=(uint8_t)station;
        r->origin=SLAAC_CONFIRMED;
        r->confirmed=true;
        r->interface=link;
        r->expires=expires;
    }
    if (ferror(stdin)) return 1;
    for (size_t i=0;i<count;i++) {
        const Binding6 *r=&rows[i];
        if (r->expires<=now || !owned6(rows,count,prefix,link,r->address,r->station,now))
            continue;
        /* Reject duplicate live records, even from the same station. */
        size_t hits=0;
        for (size_t j=0;j<count;j++)
            if (rows[j].expires>now && !memcmp(rows[j].address,r->address,16)) hits++;
        char mac[18],address[INET6_ADDRSTRLEN];
        snprintf(mac,sizeof mac,"02:00:00:00:00:%02x",r->station[5]);
        if (hits!=1 || !eligible(mac)) continue;
        if (!inet_ntop(AF_INET6,r->address,address,sizeof address)) return 1;
        uint64_t ttl=r->expires-now;
        if (ttl>60) ttl=60;
        printf("add element inet kahaf_shared send6 { %s . %s timeout %" PRIu64 "s }\n",
               mac,address,ttl);
        printf("add element inet kahaf_shared recv6 { %s timeout %" PRIu64 "s }\n",
               address,ttl);
    }
    return fflush(stdout)!=0;
}
