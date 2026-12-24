#include "../../policy/portal_settings.h"
#include <assert.h>
#include <limits.h>
#include <string.h>

static PortalPrefs prefs={"Kahaf OS","+৮৮০ ১৭০০ ০০০০০০","{name} · {bill} · {date}",
    "বিল পরিশোধের সময় হয়েছে","আপনার মাসিক বিল বাকি আছে। সংযোগ চালু রাখতে নিচের তারিখের মধ্যে বিল পরিশোধ করুন।",
    "ইন্টারনেটের মেয়াদ শেষ","আপনার ইন্টারনেট ব্যবহারের মেয়াদ শেষ হয়েছে। সংযোগ আবার চালু করতে অনুগ্রহ করে বিল পরিশোধ করুন।",false,
    "আপনার ইন্টারনেট এখনও সচল হয়নি","আপনার ইন্টারনেট সক্রিয় করতে যোগাযোগ করুন।"};

static void settings_checks(sqlite3 *db)
{
    PortalSettings old,current;
    assert(!portal_settings_read(db,&old) && old.revision==1);
    PortalSettings draft=old;
    strcpy(draft.data,"Kahaf\037+৮৮০ ১৭০০ ০০০০০০\037প্রথম লাইন\nপরের লাইন\037"
        "গ্রেস\037{name}\n{bill} · {date}\037শেষ\037বিল দিন\0370");
    assert(!portal_settings_save(db,&draft));
    assert(portal_settings_save(db,&old)==STALE);
    assert(!portal_settings_read(db,&current) && current.revision==2 &&
           !strcmp(current.data,draft.data));
    const char *bad[]={"A\037javascript:alert(1)\037\037g\037m\037e\037x\0370",
        "A\0371234\037\037g\037m\037e\037x\0371",
        "A\037\037\037g\037m\037e\037\n \0370",
        "A\037\037\037g\037m\037e\037x\0372",
        "A\037\037\037g\037m\037e\037x\0370\037",
        "A\037\037\037g\037m\037e\037x\0370n\037t",
        "A\037\037\037g\037m\037e\037x\0370\037n",
        "A\037\037\037g\037m\037e\037x\0370\037\037t",
        "A\037\037\037g\037m\037e\037x\0370\037n\037 ",
        "A\037\037\037g\037m\037e\037x\0370\037n\nn\037t",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\037",
        "A\037\037\037g\037m\037e\037x\r\0370",
        "A\037\037\037g\037m\037e\037\xff\0370"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        strcpy(current.data,bad[i]);
        assert(portal_settings_save(db,&current)==BAD_INPUT);
    }
    /* A row of an earlier package has no texts for new devices, own ones follow the flag. */
    char scratch[PORTAL_MAX+1];
    PortalPrefs seen;
    assert(portal_decode(draft.data,scratch,&seen) && !strcmp(seen.start_title,prefs.start_title) &&
           !strcmp(seen.start_message,prefs.start_message));
    assert(portal_decode("A\037\037\037g\037m\037e\037x\0371\037নতুন\037এক\nদুই",scratch,&seen) && seen.show_phone &&
           !strcmp(seen.start_title,"নতুন") && !strcmp(seen.start_message,"এক\nদুই"));
    char message[1954]={0};
    for (int i=0;i<651;i++) memcpy(message+3*i,"ক",3);
    PortalPrefs view=prefs;
    view.expired_message=message;
    assert(!portal_valid(&view));
    message[1950]=0;
    assert(portal_valid(&view));
    assert(!sqlite3_exec(db,"CREATE TEMP TRIGGER refuse BEFORE UPDATE ON portal_settings "
        "BEGIN SELECT RAISE(ABORT,'cut'); END",NULL,NULL,NULL));
    old.revision=2;
    assert(portal_settings_save(db,&old)==DB_ERROR);
    assert(!sqlite3_exec(db,"DROP TRIGGER refuse",NULL,NULL,NULL));
    assert(!portal_settings_read(db,&current) && current.revision==2 &&
           !strcmp(current.data,draft.data));
    puts("PASS settings revision, Unicode limits, multiline, unsafe dial and rollback");
}

int main(int argc,char **argv)
{
    assert(argc==4);
    sqlite3 *db=NULL;
    assert(!store_open(argv[1],true,&db) && !registry_upgrade(db) && !portal_init(db));
    Plan p={20240228,28,1,500,0,false,false};
    assert(billing_grace_end(&p)==20240229);
    p.grace=INT_MAX;
    assert(billing_grace_end(&p)==-1);
    p.grace=-1;
    assert(!billing_grace_end(&p));
    p.grace=5;
    ChangeSet c={.customer=1,.request=1,.day=20240228,.change=ENROLL,.cap=2,.name="রিমা <img> {bill}",
                 .phone="01711112222",.plan=p};
    assert(!registry_change(db,&c));
    Station a={1,1,"02AB00000001"},b={1,2,"02AB00000002"};
    c.change=ATTACH;
    c.device=1;
    c.mac=a.mac;
    c.request=2;
    c.expected=1;
    assert(!registry_change(db,&c));
    c.device=2;
    c.mac=b.mac;
    c.request=3;
    c.expected=2;
    assert(!registry_change(db,&c));
    LeaseTable leases={0};
    FILE *source=tmpfile();
    assert(source && fputs("200 02:ab:00:00:00:01 192.0.2.2 * *\n",source)>=0);
    rewind(source);
    assert(lease_update(&leases,source,0xc0000201u,1,100)==LEASE_OK);
    assert(!fclose(source));
    Station resolved;
    uint8_t mac[]={2,0xab,0,0,0,1};
    assert(portal_resolve(db,&leases,101,0xc0000203u,mac,&resolved)==MISSING);
    assert(!portal_resolve(db,&leases,102,0xc0000202u,mac,&resolved));
    assert(resolved.owner==1 && resolved.device==1 && !strcmp(resolved.mac,a.mac));
    assert(portal_resolve(db,&leases,200,0xc0000202u,mac,&resolved)==MISSING && !resolved.owner);
    Notice n;
    assert(!portal_read(db,&a,20240228,&n) && n.access==ALLOW && !*n.name);
    assert(portal_render(stdout,&n,&prefs)==BAD_INPUT);
    assert(!portal_read(db,&a,20240229,&n) && n.access==ALLOW_GRACE && n.pending && n.due==20240304);
    settings_checks(db);
    assert(portal_ack(db,&a,20240229,&n)==STALE);
    assert(!portal_read(db,&a,20240229,&n) && n.settings_revision==2);
    prefs.grace_message="প্রথম লাইন\nদ্বিতীয় লাইন {bill}";
    FILE *f=fopen(argv[2],"wx");
    assert(f && !portal_render(f,&n,&prefs) && !fclose(f));
    assert(portal_ack(db,&b,20240229,&n)==STALE);
    Entry e;
    assert(!store_apply(db,1,0,1,20240229,PAY,125,AUTO,&e));
    assert(portal_ack(db,&a,20240229,&n)==STALE);
    assert(!portal_read(db,&a,20240229,&n) && n.pending && n.credit==125);
    assert(!portal_ack(db,&a,20240229,&n));
    assert(portal_ack(db,&a,20240229,&n)==STALE);
    assert(!sqlite3_close(db) && !store_open(argv[1],false,&db) && !portal_init(db));
    PortalSettings reloaded;
    assert(!portal_settings_read(db,&reloaded) && reloaded.revision==2);
    assert(!portal_read(db,&b,20240304,&n) && !n.pending && n.access==ALLOW_GRACE);
    assert(!portal_read(db,&a,20240305,&n) && n.access==NOTICE_ONLY && !n.pending);
    prefs.show_phone=true;
    prefs.support="javascript:alert(1)";
    assert(portal_render(stdout,&n,&prefs)==BAD_INPUT);
    prefs.support="";
    f=fopen(argv[3],"wx");
    assert(f && !portal_render(f,&n,&prefs) && !fclose(f));
    assert(!store_apply(db,1,1,2,20240305,PAY,375,PAID_END,&e));
    assert(!portal_read(db,&a,20240305,&n) && n.access==ALLOW);
    assert(!portal_read(db,&a,20240329,&n) && n.pending);
    assert(!store_policy(db,1,2,3,20240329,false,true));
    assert(portal_ack(db,&a,20240329,&n)==STALE);
    assert(!portal_read(db,&a,20240330,&n) && n.access==NOTICE_ONLY && n.due==20240329);
    assert(!store_policy(db,1,3,4,20240330,true,true));
    assert(!portal_read(db,&a,20240330,&n) && n.access==DENY && !*n.name);
    assert(portal_read(db,&a,20240329,&n)==CLOCK_BACK);
    c.change=DETACH;
    c.request=4;
    c.expected=3;
    c.day=20240330;
    assert(!registry_change(db,&c));
    assert(portal_read(db,&b,20240330,&n)==MISSING && !*n.phone);
    assert(!sqlite3_close(db));
    puts("PASS portal grace, replay, cross-device restart, renewal, expiry, blocked and detached");
}
