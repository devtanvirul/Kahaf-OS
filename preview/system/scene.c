/* The played ISP: made-up customers whose last months pass through the real
 * programs when the page opens, and the calls that the page makes. */
#define _GNU_SOURCE
#include "demo.h"
#include "backend/admin.h"
#include "backend/storage.h"
#include "backend/registry.h"
#include "control/control.h"
#include "enforce/decide.h"
#include "panel/panel.h"
#include "policy/claims.h"
#include "policy/foreign.h"
#include "policy/guest_code.h"
#include "policy/payment_note.h"
#include "policy/payqr.h"
#include "policy/rates.h"
#include "traffic/live.h"
#include "traffic/recorder.h"
#include <emscripten.h>
#include <emscripten/html5.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define DAY 86400000LL
#define DHAKA 21600000LL
enum { PAST=76 };

/* From today: the day on which the last paid month ends, and how it goes on. */
enum After { PAYS, BLOCKED_NOW, LATER };
typedef struct {
    const char *name,*phone,*team,*area,*point,*note;
    int fee,grace,end,cap,down,up;
    enum After after;
    int link,early; /* days that the payments come before the end */
    int method;
} Person;
static const Person people[]={
    {"রহিম উদ্দিন","01700000001","উত্তর পাড়া","বাড়ি ১২, গলি ৩","AP-1 ছাদ","",500,7,-3,3,10,5,PAYS,1,0,1},
    {"Nadia Islam","01700000002","উত্তর পাড়া","বাড়ি ১৪","AP-1 ছাদ","",500,7,16,3,10,5,PAYS,1,0,2},
    {"Arafat Hasan","01700000003","বাজার রোড","দোকান ৭","AP-2 মোড়","নিজের রাউটার আছে",800,5,10,5,20,10,PAYS,2,1,2},
    {"Tanisha Ray","01700000004","উত্তর পাড়া","বাড়ি ২১","AP-1 ছাদ","",500,3,-6,3,10,5,PAYS,1,-1,2},
    {"Sami Ahmed","01700000005","বাজার রোড","ফ্ল্যাট ৪বি","AP-2 মোড়","",1000,7,30,4,40,20,PAYS,3,0,3},
    {"Faria Noor","01700000006","নিজের লোক","","AP-1 ছাদ","অফিসের স্টাফ",0,0,0,5,0,0,PAYS,1,0,0},
    {"Rana Das","01700000007","দক্ষিণ পাড়া","বাড়ি ৩","AP-3 পুকুর পাড়","",600,5,0,3,15,5,PAYS,1,-1,1},
    {"Adil Khan","01700000008","দক্ষিণ পাড়া","বাড়ি ৯","AP-3 পুকুর পাড়","লাইন আপাতত বন্ধ রাখতে বলেছে",500,7,5,2,10,5,BLOCKED_NOW,1,0,1},
    {"Shirin Akter","01700000009","দক্ষিণ পাড়া","বাড়ি ১১","AP-3 পুকুর পাড়","বেতন পেলে দিবে",500,3,-2,3,10,5,LATER,1,0,1},
    {"Kamal Hossain","01700000010","বাজার রোড","দোকান ২","AP-2 মোড়","",500,7,12,3,10,5,PAYS,2,2,1},
    {"Mitu Begum","01700000011","উত্তর পাড়া","বাড়ি ১৯","AP-1 ছাদ","",700,5,-1,3,15,5,PAYS,1,0,2},
    {"জামাল স্টোর","01700000012","বাজার রোড","দোকান ১৫","AP-2 মোড়","ক্যাশ মেমো লাগে",1500,10,20,8,50,25,PAYS,3,0,4},
    {"Hasan Mahmud","01700000013","দক্ষিণ পাড়া","বাড়ি ২২","AP-3 পুকুর পাড়","",500,0,-2,3,10,5,PAYS,1,-2,1},
    {"Priya Saha","01700000014","উত্তর পাড়া","বাড়ি ৮","AP-1 ছাদ","",600,5,3,3,15,5,PAYS,1,0,2},
};
enum { PEOPLE=sizeof people/sizeof *people };

/* owner 0: not registered. day: when it is added, from today. */
static const struct { int owner,net,last,daily,day; const char *name,*port; } things[]={
    {1,NET_CUSTOMER,21,2600,-74,"Pixel-8","phy0-ap1"}, {2,NET_CUSTOMER,22,3400,-74,"iPhone","phy1-ap1"},
    {3,NET_CUSTOMER,23,9800,-74,"TL-WR841N","lan1"}, {4,NET_CUSTOMER,24,1900,-74,"Redmi-Note-13","phy0-ap1"},
    {5,NET_CUSTOMER,25,5200,-74,"DESKTOP-SAMI","lan2"}, {5,NET_CUSTOMER,26,2100,-50,"Galaxy-S23","phy1-ap1"},
    {6,NET_CUSTOMER,27,1200,-74,"Pixel-9","phy0-ap1"}, {7,NET_CUSTOMER,28,2300,-74,"realme-C55","phy0-ap1"},
    {8,NET_CUSTOMER,29,800,-74,"Tab-A9","phy0-ap1"}, {9,NET_CUSTOMER,30,1700,-74,"OPPO-A18","phy0-ap1"},
    {10,NET_CUSTOMER,31,2900,-74,"vivo-Y36","phy1-ap1"}, {11,NET_CUSTOMER,32,3900,-74,"Galaxy-A35","phy1-ap1"},
    {12,NET_CUSTOMER,33,7600,-74,"Archer-C6","lan1"}, {12,NET_CUSTOMER,34,900,-30,"CCTV-DVR","lan1"},
    {13,NET_CUSTOMER,35,2200,-74,"Infinix-Note-30","phy0-ap1"}, {14,NET_CUSTOMER,36,3100,-74,"iPhone","phy1-ap1"},
    {0,NET_CUSTOMER,51,0,0,"Infinix-Hot-40","phy0-ap1"}, {0,NET_CUSTOMER,52,0,0,"POCO-X6","phy1-ap1"},
    {0,NET_HOME,120,4000,0,"Office-PC","lan3"}, {0,NET_HOME,121,1500,0,"Malik-Phone","phy1-ap0"},
    {0,NET_HOME,122,2500,0,"Smart-TV","phy1-ap0"}, {0,NET_GUEST,20,300,0,"Visitor-Phone","phy1-ap2"},
};
enum { THINGS=sizeof things/sizeof *things };

static sqlite3 *book; /* only while the past is made */
static int64_t morning; /* midnight of the first day in Dhaka, UTC ms */
static char said[200];
static bool fail(const char *what,int line,int rc)
{
    snprintf(said,sizeof said,"%s (line %d): %d %s",what,line,rc,book ? sqlite3_errmsg(book) : "");
    return false;
}
#define NEED(x) do { int rc_=(int)(x); if (rc_) return fail(#x,__LINE__,rc_); } while (0)

/* ---- the counters of nft */
typedef struct { uint64_t key; const Gadget *g; int64_t at; double up,down; bool open; } Count;
static Count counts[METER_MAX];
static size_t counted;
static Recorder recorder;
static Decider decider;
static Live live;
static double wan_down=6.1e11,wan_up=8.8e10;

static double noise(uint32_t a,uint32_t b)
{
    uint32_t h=a*2654435761u^b*2246822519u;
    h=(h^h>>15)*3266489917u;
    return (double)(h^h>>16)/4294967296.0;
}

/* Bytes that a device downloads between two moments. */
static double flow(const Gadget *g,int64_t from,int64_t to)
{
    static const double hours[12]={3.5,1.5,.6,1.2,4,6,7,8,9,14,25,20.2}; /* in percent, sums to 100 */
    double sum=0;
    uint32_t id=(uint32_t)g->mac[5]<<8|g->mac[4];
    while (from<to) {
        int64_t local=from+DHAKA,slot=local/7200000,end=(slot+1)*7200000-DHAKA;
        if (end>to) end=to;
        double day=.55+.9*noise(id,(uint32_t)(slot/12)),part=.6+.8*noise(id+7,(uint32_t)slot);
        double rate=g->daily*1e6*day*hours[slot%12]*part/100/7200000;
        if (to-from<120000) {
            /* What one sees live: bursts, and pauses in between. */
            double t=(double)(from/1000)/6+id%97;
            double wave=.5+.5*sin(t*1.3)*sin(t*.37+id%13);
            rate=g->daily*1e6/86400000*(.4+hours[slot%12]/8)*(.1+7*wave*wave*wave);
        }
        sum+=rate*(double)(end-from);
        from=end;
    }
    return sum;
}

static void run_on(void)
{
    int64_t now=demo_now();
    for (size_t i=0;i<counted;i++) {
        Count *c=counts+i;
        if (now>c->at && c->g && c->g->here && c->open) {
            double down=flow(c->g,c->at,now);
            c->down+=down;
            c->up+=down*(.08+.1*noise(c->g->mac[5],3));
            wan_down+=down;
            wan_up+=down*.12;
        }
        if (now>c->at) c->at=now;
    }
}

static enum MeterResult meter_set(void *context,bool reset,const Station *rows,size_t count)
{
    static Count old[METER_MAX];
    (void)context;
    run_on();
    memcpy(old,counts,counted*sizeof *old);
    size_t before=reset ? 0 : counted;
    counted=0;
    for (size_t i=0;i<count;i++) {
        Count *c=&counts[counted++];
        *c=(Count){.key=rows[i].key,.at=demo_now(),.open=true};
        for (int k=0;k<gadget_count;k++) if (!memcmp(gadgets[k].mac,rows[i].mac,6)) c->g=gadgets+k;
        for (size_t k=0;k<before;k++) if (old[k].key==c->key) *c=old[k];
    }
    return METER_OK;
}
static enum MeterResult meter_read(void *context,Reading *rows,size_t *count)
{
    (void)context;
    run_on();
    for (*count=0;*count<counted;++*count)
        rows[*count]=(Reading){counts[*count].key,(uint64_t)counts[*count].up,(uint64_t)counts[*count].down};
    return METER_OK;
}
static bool clocked(void *context,int64_t *wall,int64_t *boot,bool *synced)
{
    (void)context;
    *wall=demo_now()/1000;
    *boot=(demo_now()-clock_begun)/1000;
    return *synced=true;
}

/* ---- the rules of nft */
static bool passes(const Gadget *g)
{
    if (!helper_on(CONTROL_POLICY) || helper_plain()) return true;
    for (size_t i=0;i<decider.count;i++) if (!memcmp(decider.rows[i].mac,g->mac,6)) return !decider.rows[i].late;
    return false;
}
static void open_close(void)
{
    run_on();
    for (size_t i=0;i<counted;i++) counts[i].open=counts[i].g && passes(counts[i].g);
}
static enum GateResult gate_set(void *context,const Pass *rows,size_t count,bool *offload,uint32_t *share)
{
    (void)context; (void)rows; (void)count;
    *offload=false;
    *share=0;
    return GATE_OK;
}
static enum GateResult gate_check(void *context,bool *offload,uint32_t *share) { return gate_set(context,NULL,0,offload,share); }

static void services(void)
{
    bool plain=helper_plain();
    if (helper_on(CONTROL_POLICY) && !plain) {
        decide_step(&decider);
        access_state_write(DEMO_RUN,&decider.state);
    } else access_state_clear(DEMO_RUN);
    open_close();
    if (helper_on(CONTROL_TRAFFIC)) {
        recorder_step(&recorder);
        traffic_state_write(DEMO_RUN,&recorder.state);
    } else traffic_state_clear(DEMO_RUN);
}

/* ---- what the kernel says about itself */
static void put(const char *path,const char *format,...)
{
    va_list args;
    FILE *f=fopen(path,"w");
    if (!f) return;
    va_start(args,format);
    vfprintf(f,format,args);
    va_end(args);
    fclose(f);
}

static void folder(const char *path)
{
    char part[128];
    for (size_t i=1;i<=strlen(path) && i<sizeof part;i++) if (path[i]=='/' || !path[i]) {
        memcpy(part,path,i);
        part[i]=0;
        mkdir(part,0755);
    }
}

static void interface(const char *name,const char *kind,int speed)
{
    char path[128];
#define PUT(file,...) do { snprintf(path,sizeof path,"/sys/class/net/%s/%s",name,file); put(path,__VA_ARGS__); } while (0)
    snprintf(path,sizeof path,"/sys/class/net/%s/statistics",name);
    folder(path);
    PUT("operstate","%s\n",speed ? "up" : "down");
    PUT("carrier","%d\n",speed ? 1 : 0);
    PUT("type","1\n");
    PUT("uevent","DEVTYPE=%s\nINTERFACE=%s\n",kind,name);
    if (speed) { PUT("speed","%d\n",speed); PUT("duplex","full\n"); }
    if (!strcmp(kind,"bridge") || !strcmp(kind,"wlan")) {
        snprintf(path,sizeof path,"/sys/class/net/%s/%s",name,kind[0]=='b' ? "bridge" : "phy80211");
        mkdir(path,0755);
    }
#undef PUT
}

static void house(void)
{
    folder("/proc/net");
    folder("/tmp/sysinfo");
    folder("/etc");
    folder("/sys/class/thermal/thermal_zone0");
    put("/tmp/sysinfo/model","Cudy WR3000S v1\n");
    put("/etc/openwrt_release","DISTRIB_ID='OpenWrt'\nDISTRIB_DESCRIPTION='OpenWrt 25.12.6'\n");
    interface("wan","dsa",1000);
    interface("lan1","dsa",1000);
    interface("lan2","dsa",1000);
    interface("lan3","dsa",100);
    interface("lan4","dsa",0);
    interface("br-lan","bridge",1000);
    interface("br-customers","bridge",1000);
    interface("br-kguest","bridge",1000);
    const char *const radios[]={"phy0-ap0","phy0-ap1","phy1-ap0","phy1-ap1","phy1-ap2"};
    for (int i=0;i<5;i++) interface(radios[i],"wlan",0);
    put("/proc/net/route","Iface\tDestination\tGateway\tFlags\tRefCnt\tUse\tMetric\tMask\tMTU\tWindow\tIRTT\n"
        "wan\t00000000\t01406440\t0003\t0\t0\t0\t00000000\t0\t0\t0\n");
}

static void gauges(void)
{
    double t=(double)(demo_now()/1000);
    int64_t up=356400+(int64_t)emscripten_get_now()/1000;
    put("/proc/uptime","%lld.10 %lld.00\n",(long long)up,(long long)up*3);
    put("/proc/loadavg","%.2f %.2f 0.11 1/92 4021\n",.16+.12*sin(t/7),.14+.05*sin(t/60));
    put("/proc/meminfo","MemTotal:         247808 kB\nMemFree:           98000 kB\nMemAvailable:     %d kB\n",151000+(int)(1500*sin(t/9)));
    put("/sys/class/thermal/thermal_zone0/temp","%d\n",47600+(int)(900*sin(t/40)));
    run_on();
    static int64_t at;
    static double home=4.2e10;
    if (at) home+=(double)(demo_now()-at)/1000*90000;
    at=demo_now();
#define BYTES(name,rx,tx) put("/sys/class/net/" name "/statistics/rx_bytes","%.0f\n",rx); put("/sys/class/net/" name "/statistics/tx_bytes","%.0f\n",tx)
    BYTES("wan",wan_down+home,wan_up+home/9);
    BYTES("br-customers",wan_up,wan_down);
    BYTES("br-lan",home/9,home);
#undef BYTES
}

static void leases(void)
{
    FILE *f=fopen(DEMO_LEASES,"w");
    if (!f) return;
    for (int i=0;i<gadget_count;i++) {
        const Gadget *g=gadgets+i;
        unsigned char a[4];
        gadget_address(g,a);
        if (g->here) fprintf(f,"%lld %02x:%02x:%02x:%02x:%02x:%02x %u.%u.%u.%u %s *\n",(long long)(demo_now()/1000+43200),
            g->mac[0],g->mac[1],g->mac[2],g->mac[3],g->mac[4],g->mac[5],a[0],a[1],a[2],a[3],g->name);
    }
    fclose(f);
    chmod(DEMO_LEASES,0644);
}

static void conflict(bool on)
{
    ForeignState s={.beat=(demo_now()-clock_begun)/1000,.mode=FOREIGN_BLOCKED,.count=on};
    s.rows[0]=(ForeignRow){.last=s.beat,.mac={0x02,0xCA,0x44,0,0,0x09},.kind=FOREIGN_DHCP,.via=1,.address={192,168,0,1},.port="lan1"};
    foreign_write(DEMO_RUN,&s);
}

/* ---- the past */
static int date(int64_t ms)
{
    time_t t=(time_t)((ms+DHAKA)/1000);
    struct tm tm;
    gmtime_r(&t,&tm);
    return (tm.tm_year+1900)*10000+(tm.tm_mon+1)*100+tm.tm_mday;
}
static int today;
static int from_today(int days) { return billing_shift(today,days); }
static int month_before(int day,int count)
{
    int month=day/10000*12+day/100%100-1-count,d=day%100;
    static const int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    int most=lengths[month%12]+(month%12==1 && !(month/12%4));
    return month/12*10000+(month%12+1)*100+(d>most ? most : d);
}

static void mac_of(int thing,char out[13])
{
    const unsigned char *m=gadgets[thing].mac;
    snprintf(out,13,"%02X%02X%02X%02X%02X%02X",m[0],m[1],m[2],m[3],m[4],m[5]);
}

static int profile(int owner,sqlite3_int64 *version)
{
    Profile p;
    int rc=registry_profile(book,owner,&p);
    *version=rc ? 0 : p.version;
    return rc;
}

static bool enroll(int id,int day)
{
    const Person *p=people+id-1;
    ChangeSet c={.change=ENROLL,.customer=id,.request=1,.day=day,.name=p->name,.phone=p->phone,.cap=p->cap};
    int end=p->fee ? month_before(from_today(p->end),2) : 0;
    c.plan=(Plan){.end=end,.anchor=p->fee ? from_today(p->end)%100 : 0,.grace=p->fee ? p->grace : -1,.fee=p->fee};
    if (!p->fee) c.plan=(Plan){.end=day,.anchor=day%100};
    NEED(registry_change(book,&c));
    sqlite3_int64 version;
    NEED(profile(id,&version));
    if (p->down) NEED(rates_append(book,id,version,&(Rates){0,day,p->down,p->up,0}));
    sqlite3_stmt *q=NULL;
    NEED(sqlite3_prepare_v2(book,"INSERT INTO customer_card(id,day,link,team,area,point,note) VALUES(?,?,?,?,?,?,?)",-1,&q,NULL));
    sqlite3_bind_int(q,1,id);
    sqlite3_bind_int(q,2,day);
    sqlite3_bind_int(q,3,p->link);
    const char *const texts[]={p->team,p->area,p->point,p->note};
    for (int i=0;i<4;i++) sqlite3_bind_text(q,4+i,texts[i],-1,SQLITE_STATIC);
    sqlite3_step(q);
    NEED(sqlite3_finalize(q));
    return true;
}

static bool attach(int thing,int day)
{
    char mac[13];
    sqlite3_int64 version;
    mac_of(thing,mac);
    NEED(profile(things[thing].owner,&version));
    Profile p;
    NEED(registry_profile(book,things[thing].owner,&p));
    NEED(registry_change(book,&(ChangeSet){.change=ATTACH,.customer=p.id,.expected=p.version,.request=p.request+1,.device=thing+1,.day=day,.mac=mac}));
    return true;
}

static bool pay(int id,int day,int64_t amount,int method,const char *reference)
{
    Entry e,done;
    NEED(store_latest(book,(uint64_t)id,&e));
    const Account *a=&e.account;
    int rc=store_apply(book,(uint64_t)id,a->revision,a->last_request+1,day,PAY,amount,PAID_END,&done);
    if (rc) return fail("payment",id,rc);
    PaymentNote note={.method=(unsigned char)method};
    snprintf(note.reference,sizeof note.reference,"%s",reference);
    NEED(sqlite3_exec(book,"BEGIN",NULL,NULL,NULL));
    if (method) NEED(note_save(book,&done,false,&note));
    NEED(sqlite3_exec(book,"COMMIT",NULL,NULL,NULL));
    return true;
}

static bool one_day(int back)
{
    int day=from_today(-back);
    if (back==PAST-1) for (int i=1;i<=PEOPLE;i++) if (!enroll(i,day)) return false;
    for (int i=0;i<THINGS;i++) if (things[i].owner && things[i].day==-back && !attach(i,day)) return false;
    for (int i=0;i<PEOPLE;i++) {
        const Person *p=people+i;
        int due[2]={month_before(from_today(p->end),2),month_before(from_today(p->end),1)};
        for (int k=0;p->fee && k<2;k++) {
            int when=billing_shift(due[k],-p->early);
            if (when<from_today(1-PAST)) when=from_today(1-PAST);
            char tx[24];
            snprintf(tx,sizeof tx,"DEMO%02d%dTX",i+1,k+1);
            if (when==day && !pay(i+1,day,p->fee,p->method,p->method==1 ? "" : tx)) return false;
        }
    }
    if (back==20 && !pay(10,day,200,1,"অগ্রিম")) return false;
    if (!back) {
        Entry e;
        sqlite3_int64 version;
        for (int i=0;i<PEOPLE;i++) if (people[i].after!=PAYS) {
            Plan plan;
            NEED(store_latest(book,(uint64_t)i+1,&e));
            NEED(profile(i+1,&version));
            plan=e.account.plan;
            if (people[i].after==BLOCKED_NOW) plan.blocked=true;
            else NEED(billing_postpone(&e.account,day,from_today(12),&plan));
            NEED(store_plan(book,(uint64_t)i+1,(uint64_t)version,e.account.revision,day,plan));
        }
        NEED(guest_save(book,6,guest_number("WIFI26")));
        NEED(!phone_texts(book,"নীলাকাশ ব্রডব্যান্ড\037" "01700000000\037" "বিল দিতে বা সমস্যা হলে এই নম্বরে কল করুন।\037"));
        PayQr qr={.shown=QR_ON|QR_GRACE|QR_EXPIRED,.open=OPEN_ON|OPEN_BKASH|OPEN_NAGAD,.pace=128,.side=29,.name="নীলাকাশ ব্রডব্যান্ড (নমুনা কোড)"};
        static const char bits[]="feb83bfc1410106e99debb741c35dba68b2ec1101d07faaaafe002860043e7a419e1d51f3f809a1b8ae947cca6f33768456d2a8a7130b9187d1752d28f1f68e30bfccb4dad7bd049796b34fb007acc63fa42aa90408115ba1eef8dd0a6a2ae97985d05225b0fe40dcd00";
        for (size_t i=0;i+1<sizeof bits;i+=2) sscanf(bits+i,"%2hhx",&qr.bits[i/2]);
        NEED(payqr_save(&qr));
        NEED(store_latest(book,4,&e));
        Claim claim={.owner=4,.revision=(int64_t)e.account.revision,.amount=550,.at=demo_now()/1000-1500,.day=day,.state=CLAIM_WAITS,
            .name="Tanisha Ray",.last="0004",.method=2,.tx="DEMO7K2M9Q"};
        NEED(claim_add(&claim));
        char mac[13],sql[128];
        mac_of(13,mac);
        snprintf(sql,sizeof sql,"INSERT INTO device_label VALUES('%s','দোকানের ক্যামেরা')",mac);
        NEED(sqlite3_exec(book,sql,NULL,NULL,NULL));
    }
    return true;
}

static bool past(void)
{
    int64_t real=(int64_t)emscripten_date_now();
    morning=(real+DHAKA)/DAY*DAY-DHAKA-(PAST-1)*DAY;
    clock_begun=morning-DAY;
    clock_frozen=real;
    today=date(real);
    if (chdir(DEMO_STATE)) return fail("state",__LINE__,0);
    int fd=open("billing.db",O_CREAT|O_EXCL|O_WRONLY,0600);
    if (fd>=0) close(fd);
    NEED(store_open("billing.db",true,&book));
    NEED(registry_upgrade(book));
    NEED(rates_init(book));
    NEED(note_init(book));
    NEED(note_extra(book));
    NEED(!phone_texts(book,NULL));
    sqlite3_exec(book,"PRAGMA synchronous=OFF",NULL,NULL,NULL);
    for (int back=PAST-1;back>=0;back--) {
        int64_t midnight=morning+(PAST-1-back)*DAY;
        /* Two-hour parts are kept for eight days, so only those are needed. */
        for (int slot=0;slot<12;slot++) {
            int64_t at=midnight+slot*7200000LL;
            if (at>real) break;
            if (slot && slot!=5 && back>8) continue;
            clock_frozen=at;
            services();
            if (slot==5 || (!back && at+7200000>real)) {
                if (!back) clock_frozen=real;
                else clock_frozen=at+1000;
                if (!back ? at+7200000>real : slot==5) {
                    if (!one_day(back)) return false;
                    clock_frozen+=back ? 1000 : 0;
                    services();
                }
            }
        }
    }
    int rc=sqlite3_close(book);
    book=NULL;
    clock_frozen=0;
    return !rc || fail("close",__LINE__,rc);
}

/* ---- the calls of the page */
static int signal_of_portal;
void phone_sign(int value) { signal_of_portal=value; }

EMSCRIPTEN_KEEPALIVE const char *demo_boot(void)
{
    for (int i=0;i<THINGS;i++) {
        gadgets[i]=(Gadget){.mac={0x02,0xCA,(unsigned char)(0x10+things[i].net),0,(unsigned char)things[i].last,(unsigned char)(i*37+11)},
            .net=things[i].net,.last=(unsigned char)things[i].last,.name=things[i].name,.port=things[i].port,.daily=things[i].daily,.here=things[i].net!=NET_GUEST};
    }
    gadget_count=THINGS;
    recorder.probe=(Probe){NULL,meter_set,meter_read,clocked};
    decider.probe=(GateProbe){NULL,gate_set,gate_check,clocked};
    folder(DEMO_STATE);
    folder(DEMO_RUN);
    chmod(DEMO_STATE,0700);
    chmod(DEMO_RUN,0700);
    house();
    Verifier v;
    int fd=open(DEMO_STATE "/admin.verifier",O_CREAT|O_WRONLY,0600);
    if (fd<0 || admin_provision("kahaf-demo",&v) || write(fd,&v,sizeof v)!=sizeof v || close(fd)) return "account";
    if (!past()) return said;
    leases();
    conflict(true);
    if (!writer_boot()) return "the billing program did not start";
    gauges();
    services();
    writer_idle();
    return "";
}

/* Once a second, like the loops of the services. */
EMSCRIPTEN_KEEPALIVE void demo_tick(void)
{
    static int64_t beat;
    int64_t now=demo_now();
    services();
    live_step(&live,&recorder,DEMO_RUN,meter_read,NULL);
    if (now<beat || now-beat>=5000) {
        beat=now;
        leases();
        gadgets[THINGS-1].here=false; /* the guest Wi-Fi is off at first */
        conflict(true);
        writer_idle();
    }
}

static char *answer;
static size_t answer_size;
EMSCRIPTEN_KEEPALIVE size_t demo_size(void) { return answer_size; }

EMSCRIPTEN_KEEPALIVE const char *demo_panel(const char *route,const char *cookie,const char *csrf,const char *body,int len)
{
    static char copy[16384];
    free(answer);
    answer=NULL;
    answer_size=0;
    if (len<0 || (size_t)len>=sizeof copy) return "";
    memcpy(copy,body,(size_t)len);
    copy[len]=0;
    if (!strcmp(route,"/api/status") || !strcmp(route,"/api/live") || !strcmp(route,"/api/monitor")) gauges();
    FILE *f=open_memstream(&answer,&answer_size);
    if (!f) return "";
    panel_request(f,route,cookie,csrf,copy,(size_t)len);
    fclose(f);
    if (strcmp(route,"/api/live") && strcmp(route,"/api/status") && strcmp(route,"/api/monitor")) services();
    return answer;
}

/* One page view of the phone at this address, as raw HTTP. */
EMSCRIPTEN_KEEPALIVE const char *demo_phone(int gadget,const char *raw,int len)
{
    unsigned char a[4];
    free(answer);
    gadget_address(gadgets+gadget,a);
    answer=phone_request((uint32_t)a[0]<<24|(uint32_t)a[1]<<16|(uint32_t)a[2]<<8|a[3],raw,(size_t)len,&answer_size);
    services();
    return answer ? answer : "";
}
EMSCRIPTEN_KEEPALIVE int demo_sign(void) { return signal_of_portal; }

/* 0 no internet, 1 the reminder first, 2 internet. */
EMSCRIPTEN_KEEPALIVE int demo_internet(int gadget)
{
    const Gadget *g=gadgets+gadget;
    if (!helper_on(CONTROL_POLICY) || helper_plain()) return 2;
    for (size_t i=0;i<decider.count;i++) if (!memcmp(decider.rows[i].mac,g->mac,6)) return decider.rows[i].late ? 0 : decider.rows[i].grace ? 1 : 2;
    return 0;
}
EMSCRIPTEN_KEEPALIVE int demo_notices(void) { return helper_on(CONTROL_PORTAL) && !helper_plain(); }

/* A line for every phone of the customer network: index, name, MAC, there or
 * not, customer and the customer's name, 0 and nothing without one. */
EMSCRIPTEN_KEEPALIVE const char *demo_gadgets(void)
{
    static char out[8192];
    size_t n=0;
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    *out=0;
    if (!sqlite3_open_v2(DEMO_STATE "/billing.db",&db,SQLITE_OPEN_READONLY,NULL) &&
        !sqlite3_prepare_v2(db,"SELECT c.id,c.name FROM device d JOIN customer c ON c.id=d.owner WHERE d.mac=?",-1,&q,NULL))
        for (int i=0;i<gadget_count;i++) if (gadgets[i].net==NET_CUSTOMER) {
            char mac[13];
            mac_of(i,mac);
            sqlite3_bind_text(q,1,mac,-1,SQLITE_STATIC);
            bool owned=sqlite3_step(q)==SQLITE_ROW;
            n+=(size_t)snprintf(out+n,sizeof out-n,"%d\t%s\t%s\t%d\t%lld\t%s\n",i,gadgets[i].name,mac,gadgets[i].here,
                owned ? (long long)sqlite3_column_int64(q,0) : 0,owned ? (const char *)sqlite3_column_text(q,1) : "");
            sqlite3_reset(q);
        }
    sqlite3_finalize(q);
    sqlite3_close(db);
    return out;
}
/* A line for every customer: number, enum State, name. */
EMSCRIPTEN_KEEPALIVE const char *demo_people(void)
{
    static char out[8192];
    size_t n=0;
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    *out=0;
    if (!sqlite3_open_v2(DEMO_STATE "/billing.db",&db,SQLITE_OPEN_READONLY,NULL) &&
        !sqlite3_prepare_v2(db,"SELECT id,name FROM customer WHERE retired=0 ORDER BY id",-1,&q,NULL))
        while (sqlite3_step(q)==SQLITE_ROW && n+300<sizeof out) {
            Entry e;
            long long id=sqlite3_column_int64(q,0);
            if (store_latest(db,(uint64_t)id,&e)) continue;
            n+=(size_t)snprintf(out+n,sizeof out-n,"%lld\t%d\t%s\n",id,(int)billing_state(&e.account.plan,date(demo_now())),(const char *)sqlite3_column_text(q,1));
        }
    sqlite3_finalize(q);
    sqlite3_close(db);
    return out;
}
EMSCRIPTEN_KEEPALIVE void demo_here(int gadget,int here) { gadgets[gadget].here=here; leases(); }

/* The next day at the same hour. The programs see every midnight in between. */
EMSCRIPTEN_KEEPALIVE void demo_days(int days)
{
    while (days-->0) {
        int64_t from=demo_now(),to=from+DAY;
        for (int64_t at=((from+DHAKA)/7200000+1)*7200000-DHAKA;at<to;at+=7200000) {
            clock_frozen=at;
            conflict(true);
            services();
        }
        clock_frozen=0;
        clock_offset+=DAY;
        conflict(true);
        services();
        leases();
        writer_idle();
    }
}
EMSCRIPTEN_KEEPALIVE double demo_clock(void) { return (double)demo_now(); }

int panel_upload(const char *cookie,const char *csrf);
EMSCRIPTEN_KEEPALIVE int demo_upload(const char *cookie,const char *csrf,const unsigned char *data,int size)
{
    int fd=panel_upload(cookie,csrf);
    if (fd<0) return 0;
    bool ok=write(fd,data,(size_t)size)==size;
    close(fd);
    return ok;
}
EMSCRIPTEN_KEEPALIVE int demo_written(void) { return helper_written(); }
