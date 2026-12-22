#define _GNU_SOURCE
/* Wi-Fi networks of the customer interface, and no others. Before a change the
 * complete old file is kept on flash. Unless the owner confirms in time, it
 * comes back, also after a crash or a power cut. A file that somebody else has
 * changed in the meantime is left alone. */
#include "wifi.h"
#include "control.h"
#include "tool.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef CONFIG_DIR
#define CONFIG_DIR "/etc/config"
#endif
/* Not below /etc/kahaf: that directory belongs to the service account. */
#ifndef KEEP_DIR
#define KEEP_DIR "/etc/kahaf-control"
#endif
#ifndef WIFI_TOOL
#define WIFI_TOOL "/sbin/wifi"
#endif
#ifndef WIFI_WINDOW
#define WIFI_WINDOW WIFI_SECONDS
#endif
#define LIVE CONFIG_DIR "/wireless"
#define BEFORE KEEP_DIR "/before"
#define AFTER KEEP_DIR "/after"
enum { FILE_LIMIT=65536, NETWORKS=8, SECTIONS=32 };

typedef struct {
    char section[64],radio[64],name[33],encryption[32];
    bool enabled,key;
} Network;

static bool pending;
static time_t deadline;
static unsigned char file[FILE_LIMIT+1];

static time_t uptime(void)
{
    struct timespec now;
    clock_gettime(CLOCK_BOOTTIME,&now);
    return now.tv_sec;
}

/* Length of a private regular file of root, or -1. */
static ssize_t load(const char *path)
{
    struct stat st;
    ssize_t used=0,n=1;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    bool ok=fd>=0 && !fstat(fd,&st) && S_ISREG(st.st_mode) && !st.st_uid && !(st.st_mode&0022);
    while (ok && used<=FILE_LIMIT && (n=read(fd,file+used,(size_t)(FILE_LIMIT+1-used)))>0) used+=n;
    if (fd>=0) close(fd);
    return ok && !n && used<=FILE_LIMIT ? used : -1;
}

/* Either the complete new file or the old one survives a power cut. */
static bool save(const char *dir,const char *path,const unsigned char *data,size_t n)
{
    char temporary[128];
    snprintf(temporary,sizeof temporary,"%s/.kahaf.new",dir);
    unlink(temporary);
    int fd=open(temporary,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    bool ok=fd>=0 && write(fd,data,n)==(ssize_t)n && !fsync(fd);
    if (fd>=0 && close(fd)) ok=false;
    if (!ok || rename(temporary,path)) { unlink(temporary); return false; }
    int parent=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    ok=parent>=0 && !fsync(parent);
    if (parent>=0) close(parent);
    return ok;
}

/* Recognizes a changed file. It protects against accidents, not attacks. */
static bool revision(unsigned char out[8])
{
    ssize_t n=load(LIVE);
    uint64_t hash=14695981039346656037ULL;
    for (ssize_t i=0;i<n;i++) hash=(hash^file[i])*1099511628211ULL;
    explicit_bzero(file,sizeof file);
    for (int i=0;i<8;i++) out[i]=(unsigned char)(hash>>(56-8*i));
    return n>=0;
}

static bool reload(void)
{
    char *const args[]={WIFI_TOOL,"reload",NULL};
    return run(args,NULL,NULL,0);
}

static bool forget(void)
{
    /* The copy goes last. As long as it exists, the change is not final. */
    bool ok=(!unlink(AFTER) || errno==ENOENT) && (!unlink(BEFORE) || errno==ENOENT);
    int dir=open(KEEP_DIR,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if (dir>=0) { if (fsync(dir)) ok=false; close(dir); }
    if (ok) { pending=false; rmdir(KEEP_DIR); }
    return ok;
}

static bool restore(void)
{
    unsigned char now[8],after[8];
    if (!revision(now)) return false;
    if (load(AFTER)==8) {
        memcpy(after,file,8);
        if (memcmp(now,after,8)) {
            fprintf(stderr,"kahaf-control: Wi-Fi was changed elsewhere, nothing restored\n");
            return forget();
        }
    }
    ssize_t n=load(BEFORE);
    bool ok=n>=0 && save(CONFIG_DIR,LIVE,file,(size_t)n);
    explicit_bzero(file,sizeof file);
    if (!ok) return false;
    fprintf(stderr,"kahaf-control: earlier Wi-Fi settings are back\n");
    reload();
    return forget();
}

bool wifi_start(void)
{
    struct stat st;
    if (lstat(BEFORE,&st)) return errno==ENOENT;
    pending=true;
    deadline=uptime();
    if (restore()) return true;
    deadline=uptime()+10;
    return false;
}

void wifi_stop(void) { if (pending) restore(); }

void wifi_tick(void)
{
    /* A full or broken flash must not turn this into a busy loop. */
    if (pending && uptime()>=deadline && !restore()) deadline=uptime()+10;
}

int wifi_wait(void)
{
    if (!pending) return -1;
    time_t left=deadline-uptime();
    return left<=0 ? 0 : (int)left*1000;
}

static bool word(const char *s)
{
    size_t n=strlen(s);
    return n && n<64 && strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==n;
}

/* One option from the output of uci show. False when it is missing, a list or
 * too long. */
static bool option(const char *text,const char *config,const char *section,const char *name,char *out,size_t size)
{
    char prefix[160];
    int length=snprintf(prefix,sizeof prefix,"%s.%s.%s='",config,section,name);
    out[0]=0;
    for (const char *line=text;line && *line;line=strchr(line,'\n') ? strchr(line,'\n')+1 : NULL) {
        if (strncmp(line,prefix,(size_t)length)) continue;
        size_t used=0;
        for (const char *p=line+length;*p && *p!='\n' && used+1<size;) {
            if (*p!='\'') { out[used++]=*p++; continue; }
            if (p[1]=='\n' || !p[1]) { out[used]=0; return true; }
            if (strncmp(p,"'\\''",4)) break;
            out[used++]='\'';
            p+=4;
        }
        out[0]=0;
        return false;
    }
    return false;
}

/* Prints section number i of a type and finds its name. */
static bool show(const char *config,const char *type,int i,char *text,size_t size,char section[64])
{
    char key[64],end[32];
    snprintf(key,sizeof key,"%s.@%s[%d]",config,type,i);
    snprintf(end,sizeof end,"=%s",type);
    char *const args[]={UCI,"-q","-X","show",key,NULL};
    if (!run(args,NULL,text,size)) return false;
    size_t skip=strlen(config)+1,n;
    char *stop=strstr(text,end);
    if (!stop || strncmp(text,config,skip-1) || text[skip-1]!='.' || (n=(size_t)(stop-text)-skip)>=64) return false;
    memcpy(section,text+skip,n);
    section[n]=0;
    return word(section);
}

/* The logical interfaces on the customer device. */
static int zones(char out[NETWORKS][64])
{
    char customer[64],management[64],device[64],section[64],text[2048];
    int n=0;
    get("kahaf.main.customer",customer);
    get("kahaf.main.management",management);
    if (!customer[0] || !management[0] || !strcmp(customer,management)) return 0;
    for (int i=0;i<SECTIONS && n<NETWORKS && show("network","interface",i,text,sizeof text,section);i++)
        if (option(text,"network",section,"device",device,sizeof device) && !strcmp(device,customer))
            snprintf(out[n++],64,"%s",section);
    return n;
}

static int networks(Network out[NETWORKS])
{
    char zone[NETWORKS][64],text[2048],value[64];
    int zonesFound=zones(zone),n=0;
    for (int i=0;zonesFound && i<SECTIONS && n<NETWORKS;i++) {
        Network *w=&out[n];
        memset(w,0,sizeof *w);
        if (!show("wireless","wifi-iface",i,text,sizeof text,w->section)) break;
        bool ours=false;
        /* A Wi-Fi that also belongs to another interface is not ours. */
        if (option(text,"wireless",w->section,"network",value,sizeof value))
            for (int z=0;z<zonesFound;z++) ours|=!strcmp(value,zone[z]);
        if (!ours || !option(text,"wireless",w->section,"mode",value,sizeof value) || strcmp(value,"ap") ||
            !option(text,"wireless",w->section,"device",w->radio,sizeof w->radio) || !word(w->radio) ||
            !option(text,"wireless",w->section,"ssid",w->name,sizeof w->name)) continue;
        if (!option(text,"wireless",w->section,"encryption",w->encryption,sizeof w->encryption))
            strcpy(w->encryption,"none");
        w->key=option(text,"wireless",w->section,"key",value,sizeof value) && strlen(value)>=8;
        w->enabled=!option(text,"wireless",w->section,"disabled",value,sizeof value) || !strcmp(value,"0");
        n++;
    }
    explicit_bzero(text,sizeof text);
    explicit_bzero(value,sizeof value);
    return n;
}

static unsigned char security(const char *encryption)
{
    return !strcmp(encryption,"none") ? WIFI_OPEN : !strcmp(encryption,"sae-mixed") ? WIFI_MIXED :
        !strcmp(encryption,"sae") ? WIFI_WPA3 : WIFI_SAME;
}

static bool editing(void)
{
    char changes[64];
    char *const args[]={UCI,"-q","changes","wireless",NULL};
    return !run(args,NULL,changes,sizeof changes) || changes[0];
}

/* The value goes between single quotes, so it must not hold one. */
static bool plain(const unsigned char *s,size_t n,bool ascii)
{
    for (size_t i=0;i<n;i++)
        if (s[i]<0x20 || s[i]==0x7f || s[i]=='\'' || (ascii && s[i]>0x7e)) return false;
    return true;
}

static enum WifiResult change(const unsigned char *in)
{
    Network list[NETWORKS],check[NETWORKS];
    unsigned char now[8];
    int count=networks(list),i=in[1];
    size_t nameSize=in[12],keySize=in[45];
    const unsigned char *name=in+13,*key=in+46;
    if (i>=count) return WIFI_STALE;
    if (in[10]>1 || (in[11]>WIFI_WPA3 && in[11]!=WIFI_SAME) || !nameSize || nameSize>32 || keySize>63 ||
        (keySize && keySize<8) || !plain(name,nameSize,false) || !plain(key,keySize,true)) return WIFI_REFUSED;
    if (pending || editing()) return WIFI_WAITING;
    if (!revision(now) || memcmp(now,in+2,8)) return WIFI_STALE;
    const Network *w=&list[i];
    bool open=in[11]==WIFI_OPEN || (in[11]==WIFI_SAME && security(w->encryption)==WIFI_OPEN);
    if (open ? keySize : !keySize && !w->key) return open ? WIFI_REFUSED : WIFI_NEEDS_KEY;
    static const char *const modes[]={"none","sae-mixed","sae"};
    char script[1024];
    int n=snprintf(script,sizeof script,"set wireless.%s.ssid='%.*s'\nset wireless.%s.disabled='%d'\n",
        w->section,(int)nameSize,name,w->section,!in[10]);
    if (in[11]!=WIFI_SAME)
        n+=snprintf(script+n,sizeof script-(size_t)n,"set wireless.%s.encryption='%s'\n",w->section,modes[in[11]]);
    if (keySize)
        n+=snprintf(script+n,sizeof script-(size_t)n,"set wireless.%s.key='%.*s'\n",w->section,(int)keySize,key);
    snprintf(script+n,sizeof script-(size_t)n,"commit wireless\n");

    if (mkdir(KEEP_DIR,0700) && errno!=EEXIST) return WIFI_FAILED;
    struct stat st;
    if (lstat(KEEP_DIR,&st) || !S_ISDIR(st.st_mode) || st.st_uid || (st.st_mode&0077)) return WIFI_FAILED;
    unlink(AFTER);
    ssize_t size=load(LIVE);
    bool ok=size>=0 && save(KEEP_DIR,BEFORE,file,(size_t)size);
    explicit_bzero(file,sizeof file);
    if (!ok) { explicit_bzero(script,sizeof script); forget(); return WIFI_FAILED; }
    pending=true;
    char *const batch[]={UCI,"-q","batch",NULL},*const undo[]={UCI,"-q","revert","wireless",NULL};
    ok=run(batch,script,NULL,0);
    explicit_bzero(script,sizeof script);
    /* Batch can report success for a line that it skipped. Read it back. The
     * name of an anonymous section is no use here, it follows the options. */
    ok=ok && networks(check)==count && strlen(check[i].name)==nameSize &&
        !memcmp(check[i].name,name,nameSize) && check[i].enabled==(in[10]==1) &&
        !strcmp(check[i].encryption,in[11]==WIFI_SAME ? w->encryption : modes[in[11]]) && !editing() &&
        revision(now) && save(KEEP_DIR,AFTER,now,8) && reload();
    if (ok) { deadline=uptime()+WIFI_WINDOW; return WIFI_OK; }
    run(undo,NULL,NULL,0);
    deadline=uptime();
    if (!restore()) deadline=uptime()+10;
    return WIFI_FAILED;
}

void wifi_request(const unsigned char *in,unsigned char *out)
{
    Network list[NETWORKS];
    enum WifiResult result=WIFI_OK;
    if (in[0]==WIFI_SET) result=change(in);
    else if (in[0]==WIFI_KEEP) result=!pending ? WIFI_NOTHING : forget() ? WIFI_OK : WIFI_FAILED;
    else if (in[0]==WIFI_UNDO) result=!pending ? WIFI_NOTHING : restore() ? WIFI_OK : WIFI_FAILED;
    if (in[0]!=WIFI_READ) fprintf(stderr,"kahaf-control: Wi-Fi request %u: result %d\n",in[0],result);
    int count=networks(list),i=in[1];
    out[1]=(unsigned char)result;
    out[2]=(unsigned char)count;
    out[3]=in[1];
    if (pending) {
        time_t left=deadline-uptime();
        out[4]=(unsigned char)(left<1 ? 1 : left>255 ? 255 : left);
    }
    if (!revision(out+5) && result==WIFI_OK) out[1]=WIFI_FAILED;
    if (i>=count) return;
    char key[96],value[64];
    snprintf(key,sizeof key,"wireless.%s.band",list[i].radio);
    get(key,value);
    out[13]=list[i].enabled;
    out[14]=security(list[i].encryption);
    out[16]=!strcmp(value,"2g") ? 2 : !strcmp(value,"5g") ? 5 : !strcmp(value,"6g") ? 6 : 0;
    snprintf(key,sizeof key,"wireless.%s.disabled",list[i].radio);
    get(key,value);
    out[15]=(unsigned char)((list[i].key ? WIFI_HAS_KEY : 0)|(!strcmp(value,"1") ? WIFI_RADIO_OFF : 0));
    out[17]=(unsigned char)strlen(list[i].name);
    memcpy(out+18,list[i].name,out[17]);
}
