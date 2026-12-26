/* Made-up customers of every kind in an existing private store, written with
 * the functions of the writer itself:  customers DB COUNT
 * Customer i has the devices 02:AB:CD:00:<i>:<k>. The same input gives the
 * same records, so two stores can be compared. */
#define _POSIX_C_SOURCE 200809L
#include "../backend/registry.h"
#include "../policy/payment_note.h"
#include "../policy/portal_settings.h"
#include "../policy/rates.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int date(int days)
{
    time_t at=time(NULL)+21600+86400*(time_t)days;
    struct tm t;
    assert(gmtime_r(&at,&t));
    return (t.tm_year+1900)*10000+100*(t.tm_mon+1)+t.tm_mday;
}

int main(int argc,char **argv)
{
    static const char *first[]={"Rahim","Karim","Nusrat","Imran","Sadia","Hasan","Farzana","Jamal","Tania","Rafiq","Sharmin","Belal","Mitu","Arif","Shirin","Kamal"},
        *last[]={"Store","Ahmed","Jahan","Hossain","Islam","Traders","Akter","Uddin","Rahman","Pharmacy","Sultana"};
    sqlite3 *db=NULL;
    assert(argc==3 && !store_open(argv[1],false,&db));
    int count=atoi(argv[2]);
    assert(count>0 && count<=250);
    for (int i=1;i<=count;i++) {
        /* 7: free, 8: blocked, 9: expired, 10 and 11: grace, 23: closed account. */
        int fee=i%16==7 ? 0 : 400+100*(i%8),devices=i%13==12 ? 0 : 1+(i%5==1)+(i%17==3);
        int end=i%16==9 ? -3-i%9 : i%16==10 || i%16==11 ? -1-i%3 : 1+i*7%29;
        bool blocked=i%16==8;
        char name[64],phone[16],mac[13];
        snprintf(name,sizeof name,i%19==0 ? "আব্দুর %s %s" : "%s %s",first[i%16],last[i%11]);
        snprintf(phone,sizeof phone,i%14==13 ? "" : "017%08d",11000000+i*137);
        int start=date(-150+i%40),paid=date(end-60);
        ChangeSet c={.change=ENROLL,.customer=i,.day=start,.request=1,.cap=4,.name=name,.phone=phone,
                     .plan={.end=paid,.anchor=paid%100,.grace=i%16==9 ? 0 : i%16==7 ? -1 : 6,.fee=fee}};
        assert(!registry_change(db,&c));
        for (int k=1;k<=devices;k++) {
            snprintf(mac,sizeof mac,"02ABCD00%02X%02X",i&255,k&15);
            c=(ChangeSet){.change=ATTACH,.customer=i,.expected=k,.request=k+1,.device=0,.day=date(-90),.name=name,.phone=phone,.mac=mac,.cap=4};
            c.device=i*10+k;
            assert(!registry_change(db,&c));
        }
        if (fee) for (int n=0;n<2;n++) {
            Entry e,out;
            int day=date(end-60+30*n<-2 ? end-60+30*n : -2);
            assert(!store_latest(db,(uint64_t)i,&e));
            int rc=store_apply(db,(uint64_t)i,e.account.revision,e.account.last_request+1,day,PAY,fee+(n && i%6==0 ? 250 : 0),PAID_END,&out);
            if (rc) { fprintf(stderr,"customer %d payment %d: %d\n",i,n,rc); return 1; }
            PaymentNote note={.method=(unsigned char)(1+i%5)};
            snprintf(note.reference,sizeof note.reference,"TEST-%d-%d",i,n+1);
            assert(!note_init(db) && !sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL) &&
                !note_save(db,&out,false,&note) && !sqlite3_exec(db,"COMMIT",NULL,NULL,NULL));
        }
        if (blocked) {
            Entry e;
            assert(!store_latest(db,(uint64_t)i,&e) &&
                !store_policy(db,(uint64_t)i,e.account.revision,e.account.last_request+1,date(-1),true,false));
        }
        if (i%4==1) {
            Profile p;
            Rates r={.day=date(-1),.down=10*(1+i%5),.up=5,.priority=i%3};
            assert(!rates_init(db) && !registry_profile(db,i,&p) && !rates_append(db,i,p.version,&r));
        }
        if (i%29==23) {
            Profile p;
            assert(!registry_profile(db,i,&p));
            c=(ChangeSet){.change=RETIRE,.customer=i,.expected=p.version,.request=p.request+1,.day=date(0)};
            assert(!registry_change(db,&c));
        }
    }
    PortalSettings s;
    assert(!portal_settings_init(db) && !portal_settings_read(db,&s));
    char *at=strchr(s.data,31);
    char rest[PORTAL_MAX+1];
    snprintf(rest,sizeof rest,"\037+880 1700-000000\037%s",strchr(at+1,31)+1);
    assert(strlen(rest)+16<sizeof s.data);
    snprintf(at,sizeof s.data-(size_t)(at-s.data),"%s",rest);
    assert(!portal_settings_save(db,&s));
    return sqlite3_close(db)!=SQLITE_OK;
}
