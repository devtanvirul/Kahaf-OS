#include "../../policy/shaping.h"
#include <assert.h>
#include <string.h>

int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    assert(argc==2 && !store_open(argv[1],true,&db) && !registry_upgrade(db) && !rates_init(db));
    const int day=20261221;
    const sqlite3_int64 big=9007199254740993LL;
    ShapingLease leases[]={{big,1,2,"02AB00000001"},{big,2,3,"02AB00000002"},{1,3,4,"02AB00000003"}};
    for (int i=0;i<3;i++) {
        ChangeSet edit={.change=ENROLL,.customer=leases[i].owner,.request=1,.day=day,
                        .name="isolated",.phone="",.cap=2,.plan={day,21,5,0,0,false,false}};
        if (i!=1) assert(!registry_change(db,&edit));
        edit.change=ATTACH;
        edit.expected=i==1 ? 2 : 1;
        edit.request=edit.expected+1;
        edit.device=leases[i].device;
        edit.mac=leases[i].mac;
        assert(!registry_change(db,&edit));
    }
    assert(!rates_append(db,big,3,&(Rates){0,day,4,2,1}));
    assert(!rates_append(db,1,2,&(Rates){0,day,0,5,2}));
    FILE *f=tmpfile();
    assert(f);
    leases[1].host=2;
    assert(shaping_batch(db,leases,3,f)==EXISTS);
    leases[1].host=3;
    leases[0].mac[2]='F';
    assert(shaping_batch(db,leases,3,f)==STALE && !ftell(f));
    leases[0].mac[2]='A';
    assert(!shaping_batch(db,leases,3,f));
    rewind(f);
    char buf[4096]={0};
    assert(fread(buf,1,sizeof buf-1,f)>0);
    assert(strstr(buf,"rate 4mbit ceil 4mbit prio 0") && strstr(buf,"rate 5mbit ceil 5mbit prio 6"));
    assert(!strstr(buf,"dst_ip 192.0.2.4") && strstr(buf,"src_ip 2001:db8:1::4/128 classid 1:2"));
    assert(!fclose(f) && !shaping_batch(db,leases,3,stdout));
    assert(!sqlite3_close(db));
}
