/* Changes the synthetic registry the way the billing writer does. */
#include "../../backend/registry.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc,char **argv)
{
    if (argc<5) return 2;
    const char *names[]={"","enroll","edit","attach","replace","detach","retire"};
    int op=1;
    while (op<7 && strcmp(argv[2],names[op])) op++;
    int owner=atoi(argv[3]),device=atoi(argv[4]),version=0;
    sqlite3 *db=NULL;
    FILE *old=fopen(argv[1],"r");
    if (op==7 || store_open(argv[1],!old,&db) || registry_upgrade(db)) return 1;
    if (old) fclose(old);
    Profile p;
    if (op!=ENROLL && registry_profile(db,owner,&p)) return 1;
    if (op!=ENROLL) version=(int)p.version;
    ChangeSet c={op,owner,version,version+1,device,20260101,"Lab","01700",argc>5 ? argv[5] : NULL,9,
                 {20991231,31,5,500,0,false,false}};
    int rc=registry_change(db,&c);
    sqlite3_close(db);
    return rc ? 1 : 0;
}
