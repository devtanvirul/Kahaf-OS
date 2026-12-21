#include "../../policy/shaping.h"
#include <assert.h>
#include <string.h>

int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    assert(argc==7 && !store_open(argv[1],true,&db) && !registry_upgrade(db) && !rates_init(db));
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
    LeaseTable table={0};
    Binding6 bindings[4]={0};
    FILE *source=tmpfile();
    assert(source);
    for (int i=0;i<3;i++) {
        fprintf(source,"200 02:ab:00:00:00:0%d 192.0.2.%d * *\n",i+1,i+2);
        bindings[i]=(Binding6){.address={0x20,1,0xd,0xb8,0,1,[15]=i+2},
            .station={2,0xab,0,0,0,i+1},.origin=DHCP6_RESOLVED,.interface=3,
            .expires=201,.confirmed=true};
    }
    rewind(source);
    assert(lease_update(&table,source,0xc0000201u,1,100)==LEASE_OK);
    assert(!fclose(source));
    ShapingEvidence evidence={&table,bindings,3,3,101,0,0};
    FILE *f=tmpfile();
    assert(f);
    leases[1].host=2;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==EXISTS);
    leases[1].host=3;
    leases[0].mac[2]='F';
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE && !ftell(f));
    leases[0].mac[2]='A';
    bindings[3]=bindings[0];
    bindings[3].station[5]=8;
    evidence.count=4;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE);
    evidence.count=3;
    bindings[1].confirmed=false;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE);
    bindings[1].confirmed=true;
    table.items[2].conflict=true;
    assert(shaping_batch(db,leases,3,&evidence,f,NULL)==STALE && !ftell(f));
    table.items[2].conflict=false;
    assert(!shaping_batch(db,leases,3,&evidence,f,NULL));
    rewind(f);
    char buf[4096]={0};
    assert(fread(buf,1,sizeof buf-1,f)>0);
    assert(strstr(buf,"labwan parent 1:1 fq_codel limit 16 flows 256") && strstr(buf,"labcust parent 1:1 fq_codel limit 32 flows 256"));
    assert(strstr(buf,"rate 4mbit ceil 4mbit prio 0") && strstr(buf,"rate 5mbit ceil 5mbit prio 6"));
    assert(!strstr(buf,"dst_ip 192.0.2.4") && strstr(buf,"src_ip 2001:db8:1::4/128 classid 1:2"));
    FILE *classifier=fopen(argv[4],"wx");
    assert(classifier && !fclose(f));
    assert(!shaping_batch(db,leases,3,&evidence,stdout,classifier));
    assert(!fclose(classifier));
    evidence.pool_up=4;
    for (int i=0;i<2;i++) {
        assert(!rates_append(db,big,3,&(Rates){1+i,day,4,4,1+i}));
        assert(!rates_append(db,1,2,&(Rates){1+i,day,0,4,2-i}));
        FILE *pool=fopen(argv[i+2],"wx");
        assert(pool && !shaping_batch(db,leases,3,&evidence,pool,NULL) && !fclose(pool));
    }
    /* Retire the second owner’s only binding. Rebind station 2,
     * renew the DHCP snapshot and change the remaining account rate. */
    ChangeSet edit={.change=DETACH,.customer=1,.device=3,.expected=2,.request=3,.day=day};
    assert(!registry_change(db,&edit));
    edit=(ChangeSet){.change=REPLACE_MAC,.customer=big,.device=2,.expected=3,.request=4,
                     .day=day,.mac="02AB00000012"};
    assert(!registry_change(db,&edit));
    evidence.pool_up=0;
    evidence.now=102;
    FILE *batch=fopen(argv[5],"wx"),*replacement=fopen(argv[6],"wx");
    assert(batch && replacement);
    assert(shaping_batch(db,leases,3,&evidence,batch,replacement)==STALE);
    strcpy(leases[1].mac,edit.mac);
    assert(shaping_batch(db,leases,2,&evidence,batch,replacement)==STALE);
    assert(!ftell(batch) && !ftell(replacement));
    source=tmpfile();
    assert(source && fputs("200 02:ab:00:00:00:01 192.0.2.2 * *\n"
                           "200 02:ab:00:00:00:12 192.0.2.3 * *\n",source)>=0);
    rewind(source);
    assert(lease_update(&table,source,0xc0000201u,2,102)==LEASE_OK);
    assert(!fclose(source));
    bindings[1].station[5]=0x12;
    evidence.count=2;
    assert(!rates_append(db,big,4,&(Rates){3,day,6,3,0}));
    assert(!shaping_batch(db,leases,2,&evidence,batch,replacement));
    assert(!fclose(batch) && !fclose(replacement));
    evidence.now=200;
    assert(shaping_batch(db,leases,3,&evidence,stdout,NULL)==STALE);
    assert(!sqlite3_close(db));
}
