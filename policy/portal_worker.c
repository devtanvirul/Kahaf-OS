/* One-shot renderer for the isolated customer HTTP lab. The parent
 * supplies the actual peer and observed link identity over a private pipe. */
#define _POSIX_C_SOURCE 200809L
#include "portal.h"
#include <arpa/inet.h>
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int main(void)
{
    if (!getuid() || !geteuid()) return 1;
    static const PortalPrefs prefs={"Kahaf OS","","",
        "বিল পরিশোধের সময় হয়েছে","আপনার মাসিক বিল বাকি আছে। সংযোগ চালু রাখতে নিচের তারিখের মধ্যে বিল পরিশোধ করুন।",
        "ইন্টারনেটের মেয়াদ শেষ","আপনার ইন্টারনেট ব্যবহারের মেয়াদ শেষ হয়েছে। সংযোগ আবার চালু করতে অনুগ্রহ করে বিল পরিশোধ করুন।",false};
    uint8_t wire[11];
    if (fread(wire,1,sizeof wire,stdin)!=sizeof wire || wire[0]>1) return 1;
    Notice prior={0};
    if (wire[0] && fread(&prior,1,sizeof prior,stdin)!=sizeof prior) return 1;
    if (fgetc(stdin)!=EOF || ferror(stdin)) return 1;
    uint32_t address;
    memcpy(&address,wire+1,4);
    time_t now=time(NULL);
    if (now<=0) return 1;
    time_t local=now+21600;
    struct tm calendar;
    if (!gmtime_r(&local,&calendar)) return 1;
    int day=(calendar.tm_year+1900)*10000+(calendar.tm_mon+1)*100+calendar.tm_mday;
    LeaseTable leases={0};
    FILE *f=fopen("portal.leases","r");
    if (!f) return 1;
    int rc=lease_update(&leases,f,0xc0000201u,1,(uint64_t)now);
    if (fclose(f) || rc!=LEASE_OK) return 1;
    sqlite3 *db=NULL;
    if (store_open("portal-lab.db",false,&db)) return 1;
    Station station;
    Notice n={0};
    rc=portal_resolve(db,&leases,(uint64_t)now,ntohl(address),wire+5,&station);
    if (!rc && wire[0]) rc=portal_ack(db,&station,day,&prior);
    if (!rc && !wire[0]) rc=portal_read(db,&station,day,&n);
    if (sqlite3_close(db)) return 1;
    if (rc==MISSING || rc==STALE) return 2;
    if (rc) return 1;
    if (wire[0] || n.access==ALLOW) return 3;
    if (n.access==DENY) return 2;
    /* Binary review context never leaves the trusted listener. */
    printf("%zu\n",n.pending ? sizeof n : (size_t)0);
    if (n.pending && fwrite(&n,1,sizeof n,stdout)!=sizeof n) return 1;
    return portal_render(stdout,&n,&prefs)==OK ? 0 : 1;
}
