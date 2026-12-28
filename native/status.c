#define _GNU_SOURCE
#include "status.h"
#include "../policy/clock_rule.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <net/route.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

/* Tests replace the root at compile time. There is no runtime override. */
#ifndef STATUS_ROOT
#define STATUS_ROOT ""
#endif
#define NET STATUS_ROOT "/sys/class/net/"
enum { NONE=-1, ZONES=16, KELVIN=273150 };

/* Whole regular text file or nothing. A longer file is not truncated. */
static bool slurp(const char *path, char *buf, size_t size)
{
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return false;
    struct stat st;
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode);
    size_t used=0;
    while (ok) {
        ssize_t n=read(fd,buf+used,size-used);
        if (n<0 && errno==EINTR) continue;
        if (n<0) ok=false;
        if (n<=0) break;
        used+=(size_t)n;
        if (used==size) ok=false;
    }
    close(fd);
    if (!ok || !used || memchr(buf,0,used)) return false;
    buf[used]=0;
    return true;
}

static bool digits(const char **s, int64_t *out)
{
    const char *p=*s;
    int64_t v=0;
    if (*p<'0' || *p>'9') return false;
    for (; *p>='0' && *p<='9'; p++) {
        int d=*p-'0';
        if (v>(INT64_MAX-d)/10) return false;
        v=v*10+d;
    }
    *s=p;
    *out=v;
    return true;
}

/* One unsigned integer and an optional newline. */
static int64_t counter(const char *path)
{
    char buf[32];
    const char *p=buf;
    int64_t v;
    if (!slurp(path,buf,sizeof buf) || !digits(&p,&v) || (*p && strcmp(p,"\n"))) return NONE;
    return v;
}

/* Kernel decimals always carry two places. Returns hundredths. */
static bool hundredths(const char **s, int64_t *out)
{
    int64_t whole;
    const char *p=*s;
    if (!digits(&p,&whole) || p[0]!='.' || p[1]<'0' || p[1]>'9' || p[2]<'0' || p[2]>'9' ||
        (p[3]!=' ' && p[3]!='\n') || whole>INT64_MAX/100-1) return false;
    *out=whole*100+(p[1]-'0')*10+(p[2]-'0');
    *s=p+4;
    return true;
}

static int64_t meminfo(const char *text, const char *key)
{
    size_t len=strlen(key);
    for (const char *line=text; line; line=strchr(line,'\n')) {
        if (*line=='\n') line++;
        if (strncmp(line,key,len)) continue;
        const char *p=line+len;
        int64_t v;
        p+=strspn(p," ");
        if (!digits(&p,&v) || strncmp(p," kB\n",4) || v>INT64_MAX/1024) return NONE;
        return v*1024;
    }
    return NONE;
}

/* Printable ASCII only. Anything longer or different is unavailable. */
static void text(unsigned char *out, size_t size, const char *s, size_t len)
{
    memset(out,0,size);
    if (!len || len>=size) return;
    for (size_t i=0;i<len;i++) if (s[i]<' ' || s[i]>'~') return;
    memcpy(out,s,len);
}

static void release(unsigned char *out)
{
    char buf[2048];
    const char *key="DISTRIB_DESCRIPTION=";
    size_t len=strlen(key);
    memset(out,0,STATUS_RELEASE);
    if (!slurp(STATUS_ROOT "/etc/openwrt_release",buf,sizeof buf)) return;
    for (const char *line=buf; line; line=strchr(line,'\n')) {
        if (*line=='\n') line++;
        if (strncmp(line,key,len)) continue;
        const char *p=line+len, *end=strchr(p+(*p!=0),*p);
        if ((*p!='\'' && *p!='"') || !end || (end[1] && end[1]!='\n') ||
            memchr(p+1,'\\',(size_t)(end-p-1))) return;
        text(out,STATUS_RELEASE,p+1,(size_t)(end-p-1));
        return;
    }
}

/* Hottest usable sensor, in thousandths of a degree above absolute zero. */
static int64_t temperature(void)
{
    int64_t best=NONE;
    for (int i=0;i<ZONES;i++) {
        char path[sizeof STATUS_ROOT+64],buf[32];
        snprintf(path,sizeof path,STATUS_ROOT "/sys/class/thermal/thermal_zone%d/temp",i);
        if (!slurp(path,buf,sizeof buf)) continue;
        const char *p=buf;
        bool minus=*p=='-';
        int64_t v;
        p+=minus;
        if (!digits(&p,&v) || (*p && strcmp(p,"\n")) || v>150000) continue;
        if (minus) v=-v;
        if (v>=-50000 && v+KELVIN>best) best=v+KELVIN;
    }
    return best;
}

static void put(unsigned char *p, int64_t value)
{
    uint64_t v=value<0 ? UINT64_MAX : (uint64_t)value;
    for (int i=7;i>=0;i--,v>>=8) p[i]=(unsigned char)v;
}

static size_t read_system(unsigned char *out)
{
    int64_t f[STATUS_FIELDS];
    for (int i=0;i<STATUS_FIELDS;i++) f[i]=NONE;
    char buf[8192];
    const char *p=buf;
    int64_t a,b,c;
    if (slurp(STATUS_ROOT "/proc/uptime",buf,sizeof buf) && hundredths(&p,&a)) f[0]=a/100;
    p=buf;
    if (slurp(STATUS_ROOT "/proc/loadavg",buf,sizeof buf) &&
        hundredths(&p,&a) && hundredths(&p,&b) && hundredths(&p,&c)) f[1]=a, f[2]=b, f[3]=c;
    if (slurp(STATUS_ROOT "/proc/meminfo",buf,sizeof buf)) {
        a=meminfo(buf,"MemTotal:");
        b=meminfo(buf,"MemAvailable:");
        if (a>0) f[4]=a;
        if (a>0 && b<=a) f[5]=b;
    }
    /* The worker runs inside its private state directory. */
    struct statvfs fs;
    if (!statvfs(".",&fs) && fs.f_frsize && fs.f_blocks &&
        fs.f_blocks<=(uint64_t)INT64_MAX/fs.f_frsize) {
        f[6]=(int64_t)(fs.f_blocks*fs.f_frsize);
        if (!(fs.f_flag&ST_RDONLY) && fs.f_bavail<=fs.f_blocks)
            f[7]=(int64_t)(fs.f_bavail*fs.f_frsize);
    }
    time_t wall=time(NULL);
    if (wall>0) f[8]=wall;
    struct timex tx={.modes=0};
    if (adjtimex(&tx)>=0) f[9]=clock_rule(tx.status);
    f[10]=temperature();
    out[0]=0;
    for (int i=0;i<STATUS_FIELDS;i++) put(out+1+8*i,f[i]);
    unsigned char *model=out+1+8*STATUS_FIELDS;
    memset(model,0,STATUS_MODEL);
    if (slurp(STATUS_ROOT "/tmp/sysinfo/model",buf,sizeof buf)) {
        size_t len=strlen(buf);
        if (buf[len-1]=='\n') len--;
        text(model,STATUS_MODEL,buf,len);
    }
    release(model+STATUS_MODEL);
    return 1+8*STATUS_FIELDS+STATUS_MODEL+STATUS_RELEASE;
}

static bool usable(const char *s)
{
    size_t n=strlen(s);
    return n && n<STATUS_NAME && s[0]!='.' && s[0]!='-' && strcmp(s,"lo") &&
        strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==n;
}

void status_links(StatusLinks *links, char **names)
{
    *links=(StatusLinks){0};
    for (int i=0;i<STATUS_ROLES;i++) {
        StatusLink *l=&links->role[i];
        l->set=*names[i] && strcmp(names[i],"-");
        if (l->set && usable(names[i])) memcpy(l->name,names[i],strlen(names[i]));
    }
}

static enum LinkState link_state(const char *name)
{
    char path[sizeof NET+STATUS_NAME+32],buf[32];
    struct stat st;
    snprintf(path,sizeof path,NET "%s",name);
    if (stat(path,&st)) return errno==ENOENT ? LINK_MISSING : LINK_UNKNOWN;
    snprintf(path,sizeof path,NET "%s/operstate",name);
    if (!slurp(path,buf,sizeof buf)) return LINK_UNKNOWN;
    if (!strcmp(buf,"up\n")) return LINK_UP;
    if (!strcmp(buf,"down\n") || !strcmp(buf,"lowerlayerdown\n") || !strcmp(buf,"notpresent\n"))
        return LINK_DOWN;
    if (strcmp(buf,"unknown\n")) return LINK_UNKNOWN;
    /* Point-to-point devices such as PPPoE report only their carrier. */
    snprintf(path,sizeof path,NET "%s/carrier",name);
    int64_t carrier=counter(path);
    return carrier==1 ? LINK_UP : carrier==0 ? LINK_DOWN : LINK_UNKNOWN;
}

bool status_counters(const char *name, uint64_t *rx, uint64_t *tx)
{
    int64_t bytes[2];
    if (!usable(name)) return false;
    for (int k=0;k<2;k++) {
        char path[sizeof NET+STATUS_NAME+32];
        snprintf(path,sizeof path,NET "%s/statistics/%s",name,k ? "tx_bytes" : "rx_bytes");
        bytes[k]=counter(path);
    }
    *rx=(uint64_t)bytes[0];
    *tx=(uint64_t)bytes[1];
    return bytes[0]!=NONE && bytes[1]!=NONE;
}

const char *status_wan(const StatusLinks *links)
{
    static char last[STATUS_NAME];
    char buf[8192],best[STATUS_NAME]="";
    unsigned least=0;
    if (links->role[2].set) return links->role[2].name;
    if (!slurp(STATUS_ROOT "/proc/net/route",buf,sizeof buf)) return last;
    for (const char *line=strchr(buf,'\n'); line; line=strchr(line+1,'\n')) {
        char name[STATUS_NAME]="";  /* All its bytes are sent, so none may be left over. */
        unsigned to,flags,metric,mask;
        /* Device, destination, gateway, flags, two unused numbers, metric, mask. */
        if (sscanf(line+1,"%15[^ \t\n] %8x %*8x %4x %*d %*d %9u %8x",name,&to,&flags,&metric,&mask)!=5 ||
            to || mask || (flags&(RTF_UP|RTF_REJECT))!=RTF_UP || !usable(name) || !strncmp(name,"zt",2) ||
            !strcmp(name,links->role[0].name) || !strcmp(name,links->role[1].name)) continue;
        if (*best && metric>=least) continue;
        memcpy(best,name,sizeof best);
        least=metric;
    }
    if (*best) memcpy(last,best,sizeof last);
    return last;
}

enum LinkState status_line(const StatusLinks *links)
{
    const char *name=status_wan(links);
    return !*name ? LINK_UNSET : usable(name) ? link_state(name) : LINK_UNKNOWN;
}

static bool present(const char *name,const char *what)
{
    char path[sizeof NET+STATUS_NAME+32];
    struct stat st;
    snprintf(path,sizeof path,NET "%.15s/%s",name,what);
    return !stat(path,&st);
}

/* A socket is a port of the switch chip, or an Ethernet device with hardware
 * of its own that does not feed that chip. Wi-Fi, bridges, VLANs, PPPoE and
 * tunnels are none. */
static bool is_port(const char *name)
{
    char path[sizeof NET+STATUS_NAME+32],buf[1024];
    snprintf(path,sizeof path,NET "%.15s/type",name);
    if (counter(path)!=1) return false;
    snprintf(path,sizeof path,NET "%.15s/uevent",name);
    if (!slurp(path,buf,sizeof buf)) return false;
    const char *kind=strstr(buf,"DEVTYPE=");
    if (kind) return !strncmp(kind,"DEVTYPE=dsa\n",12);
    return present(name,"device") && !present(name,"dsa") && !present(name,"phy80211") && !present(name,"wireless");
}

static void read_ports(unsigned char *out)
{
    char names[STATUS_PORTS][STATUS_NAME]={{0}};
    int count=0;
    memset(out,0,STATUS_PORTS*STATUS_PORT);
    DIR *dir=opendir(NET);
    if (!dir) return;
    for (struct dirent *e;(e=readdir(dir));) {
        char name[STATUS_NAME]={0};
        if (!usable(e->d_name)) continue;
        memcpy(name,e->d_name,strlen(e->d_name));
        if (!is_port(name)) continue;
        int at=count;
        while (at && strcmp(name,names[at-1])<0) at--;
        if (at==STATUS_PORTS) continue;
        if (count<STATUS_PORTS) count++;
        memmove(names[at+1<STATUS_PORTS ? at+1 : at],names[at],(size_t)(count-1-at)*STATUS_NAME);
        memcpy(names[at],name,STATUS_NAME);
    }
    closedir(dir);
    for (int i=0;i<count;i++) {
        unsigned char *row=out+i*STATUS_PORT;
        char path[sizeof NET+STATUS_NAME+32],buf[32];
        memcpy(row,names[i],STATUS_NAME);
        /* The kernel refuses this for a device that is switched off. */
        snprintf(path,sizeof path,NET "%.15s/carrier",names[i]);
        int64_t carrier=counter(path);
        row[STATUS_NAME]=carrier==1 ? PORT_UP : carrier==0 ? PORT_EMPTY : PORT_OFF;
        if (carrier!=1) continue;
        snprintf(path,sizeof path,NET "%.15s/speed",names[i]);
        int64_t speed=counter(path);
        if (speed>0 && speed<=1000000)
            for (int k=0;k<4;k++) row[STATUS_NAME+1+k]=(unsigned char)(speed>>(24-8*k));
        snprintf(path,sizeof path,NET "%.15s/duplex",names[i]);
        if (slurp(path,buf,sizeof buf)) row[STATUS_NAME+5]=!strcmp(buf,"full\n") ? 1 : !strcmp(buf,"half\n") ? 2 : 0;
    }
}

static size_t read_links(const StatusLinks *links, unsigned char *out)
{
    StatusLinks all=*links;
    const char *wan=status_wan(links);
    if (*wan) {
        all.role[2].set=true;
        memmove(all.role[2].name,wan,STATUS_NAME);
    }
    links=&all;
    out[0]=0;
    for (int i=0;i<STATUS_ROLES;i++) {
        const StatusLink *l=&links->role[i];
        unsigned char *row=out+1+i*STATUS_ROW;
        int64_t bytes[2]={NONE,NONE};
        memcpy(row,l->name,STATUS_NAME);
        row[STATUS_NAME]=l->set ? LINK_UNKNOWN : LINK_UNSET;
        if (*l->name) {
            row[STATUS_NAME]=(unsigned char)link_state(l->name);
            for (int k=0;k<2;k++) {
                char path[sizeof NET+STATUS_NAME+32];
                snprintf(path,sizeof path,NET "%s/statistics/%s",l->name,k ? "tx_bytes" : "rx_bytes");
                bytes[k]=counter(path);
            }
        }
        put(row+STATUS_NAME+1,bytes[0]);
        put(row+STATUS_NAME+9,bytes[1]);
    }
    read_ports(out+1+STATUS_ROLES*STATUS_ROW);
    return STATUS_LINKS_REPLY;
}

/* Same account rule as the directory and portal. One bad account makes every
 * state count unavailable, because the others would then be too low. */
static bool states(sqlite3 *db, int day, int64_t *total, int64_t count[GRACE+1])
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT l.until_day,l.anchor,l.grace,l.fee,l.credit,l.blocked,l.forced "
        "FROM customer AS c LEFT JOIN ledger AS l ON l.id=c.id AND l.rev="
        "(SELECT max(last.rev) FROM ledger AS last WHERE last.id=c.id) WHERE c.retired=0";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return false;
    int step;
    while ((step=sqlite3_step(q))==SQLITE_ROW) {
        Plan p={sqlite3_column_int(q,0),sqlite3_column_int(q,1),sqlite3_column_int(q,2),
                sqlite3_column_int64(q,3),sqlite3_column_int64(q,4),
                sqlite3_column_int(q,5),sqlite3_column_int(q,6)};
        ++*total;
        count[billing_state(&p,day)]++;
    }
    return !sqlite3_finalize(q) && step==SQLITE_DONE;
}

static bool devices(sqlite3 *db, int64_t *total)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT count(*) FROM device d JOIN customer c ON c.id=d.owner "
        "WHERE d.mac IS NOT NULL AND c.retired=0";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return false;
    bool ok=sqlite3_step(q)==SQLITE_ROW;
    if (ok) *total=sqlite3_column_int64(q,0);
    return !sqlite3_finalize(q) && ok;
}

static size_t read_customers(sqlite3 *db, int day, unsigned char *out)
{
    int64_t total=0,bound=0,count[GRACE+1]={0},f[STATUS_COUNTS];
    for (int i=0;i<STATUS_COUNTS;i++) f[i]=NONE;
    if (db && !sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)) {
        bool accounts=states(db,day,&total,count),bindings=devices(db,&bound);
        if (sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) {
            sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
            accounts=bindings=false;
        }
        if (accounts) f[0]=total;
        if (accounts && !count[INVALID]) {
            const enum State order[]={ACTIVE,GRACE,EXPIRED,FREE,BLOCKED};
            for (int i=0;i<5;i++) f[i+1]=count[order[i]];
        }
        if (bindings) f[6]=bound;
    }
    out[0]=0;
    for (int i=0;i<STATUS_COUNTS;i++) put(out+1+8*i,f[i]);
    return 1+8*STATUS_COUNTS;
}

size_t status_request(const StatusLinks *links, Admin *admin, sqlite3 *db,
                      const unsigned char *in, size_t n, unsigned char *out,
                      int64_t now, int day)
{
    out[0]=4;
    if (n!=66 || in[0]!=1 || in[1]<STATUS_SYSTEM || in[1]>STATUS_CUSTOMERS) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_valid(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    if (in[1]==STATUS_SYSTEM) return read_system(out);
    if (in[1]==STATUS_LINKS) return read_links(links,out);
    return read_customers(db,day,out);
}
