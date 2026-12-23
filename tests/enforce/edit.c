/* Changes a synthetic registry the way the billing writer does.
 * edit DB DAY enroll OWNER END GRACE FEE | attach|replace|detach OWNER DEVICE [MAC]
 *            | retire OWNER | pay OWNER AMOUNT | block OWNER 0|1 | expire OWNER 0|1
 *            | rate OWNER DOWN UP [PRIORITY] */
#include "../../backend/registry.h"
#include "../../policy/rates.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc,char **argv)
{
    if (argc<5) return 2;
    const char *op=argv[3];
    int day=atoi(argv[2]),owner=atoi(argv[4]),a=argc>5 ? atoi(argv[5]) : 0,rc=1;
    sqlite3 *db=NULL;
    if (store_open(argv[1],access(argv[1],F_OK),&db) || registry_upgrade(db) || rates_init(db)) return 1;
    Profile p={0};
    Entry e={0};
    if (strcmp(op,"enroll") && (registry_profile(db,owner,&p) || store_latest(db,(uint64_t)owner,&e))) return 1;
    uint64_t rev=e.account.revision,request=e.account.last_request+1;
    if (!strcmp(op,"pay")) rc=store_apply(db,(uint64_t)owner,rev,request,day,PAY,a,AUTO,&e);
    else if (!strcmp(op,"block")) rc=store_policy(db,(uint64_t)owner,rev,request,day,a,e.account.plan.forced);
    else if (!strcmp(op,"expire")) rc=store_policy(db,(uint64_t)owner,rev,request,day,e.account.plan.blocked,a);
    else if (!strcmp(op,"rate")) {
        Rates r;
        if (argc<7 || argc>8 || rates_latest(db,owner,&r)) return 1;
        r.day=day; r.down=a; r.up=atoi(argv[6]); r.priority=argc>7 ? atoi(argv[7]) : 0;
        rc=rates_append(db,owner,p.version,&r);
    } else {
        ChangeSet c={.customer=owner,.expected=p.version,.request=p.version+1,.day=day,
                     .name="Lab",.phone="01700",.cap=9};
        if (!strcmp(op,"enroll") && argc==8) {
            c.change=ENROLL;
            c.plan=(Plan){a,a%100,atoi(argv[6]),atoi(argv[7]),0,false,false};
        } else {
            c.change=!strcmp(op,"attach") ? ATTACH : !strcmp(op,"replace") ? REPLACE_MAC :
                !strcmp(op,"detach") ? DETACH : RETIRE;
            c.device=c.change==RETIRE ? 0 : a;
            c.mac=argc>6 ? argv[6] : NULL;
        }
        rc=registry_change(db,&c);
    }
    sqlite3_close(db);
    return rc ? 1 : 0;
}
