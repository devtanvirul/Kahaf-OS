/* First setup and password reset for the owner, started from LuCI.
 * rpcd runs this as root, once per call, only for a signed-in LuCI user with
 * the kahaf access group. No call takes a value: the networks and the address
 * come from /etc/config/kahaf. Nothing here changes an option or a network. */
#define _GNU_SOURCE
#include "../control/tool.h"
#include "../policy/clock_rule.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <openssl/crypto.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef ACCOUNT
#define ACCOUNT "kahaf"
#endif
#ifndef HOME_DIR
#define HOME_DIR "/etc/kahaf"
#endif
#ifndef PROGRAMS
#define PROGRAMS "/usr/libexec/kahaf/"
#endif
#ifndef SERVICES
#define SERVICES "/etc/init.d/"
#endif
#ifndef WINDOW_FILE
#define WINDOW_FILE "/var/run/kahaf-setup"
#endif
#ifndef PORT
#define PORT 8443
#endif
enum { SECONDS=300 };

typedef struct { char management[64],customer[64],address[64]; } Place;
typedef struct { char print[96],address[INET_ADDRSTRLEN]; long until; bool valid; } Identity;

static const struct passwd *account(void)
{
    const struct passwd *pw=getpwnam(ACCOUNT);
    return pw && pw->pw_uid && pw->pw_gid ? pw : NULL;
}

/* The unprivileged programs do the work. in is the read end of a pipe or -1. */
static pid_t start(const struct passwd *pw,char *const args[],int in)
{
    pid_t pid=fork();
    if (pid) return pid;
    char *const env[]={"PATH=/usr/sbin:/usr/bin:/sbin:/bin",NULL};
    int null=open("/dev/null",O_RDWR|O_CLOEXEC);
    signal(SIGPIPE,SIG_DFL);
    if (null<0 || dup2(in>=0 ? in : null,0)<0 || dup2(null,1)<0 || dup2(null,2)<0 ||
        setgroups(0,NULL) || setgid(pw->pw_gid) || setuid(pw->pw_uid)) _exit(126);
    execve(args[0],args,env);
    _exit(127);
}

static bool finished(pid_t pid)
{
    int status;
    if (pid<0) return false;
    while (waitpid(pid,&status,0)<0) if (errno!=EINTR) return false;
    return WIFEXITED(status) && !WEXITSTATUS(status);
}

static long now(void)
{
    struct timespec t;
    return clock_gettime(CLOCK_MONOTONIC,&t) ? 0 : (long)t.tv_sec;
}

static bool clock_ready(void)
{
    struct timex t={.modes=0};
    return adjtimex(&t)>=0 && clock_rule(t.status);
}

/* Someone listens on the panel port. mine: and it is our account. */
static bool listening(uid_t mine)
{
    static const char *const tables[]={"/proc/net/tcp","/proc/net/tcp6"};
    char line[512],local[80];
    bool found=false;
    for (int i=0;i<2;i++) {
        FILE *f=fopen(tables[i],"re");
        if (!f) continue;
        while (!found && fgets(line,sizeof line,f)) {
            unsigned state,uid;
            char *port;
            if (sscanf(line," %*[^:]: %79s %*s %x %*s %*s %*s %u",local,&state,&uid)!=3 || state!=10) continue;
            port=strrchr(local,':');
            found=port && strtoul(port+1,NULL,16)==PORT && (!mine || uid==mine);
        }
        fclose(f);
    }
    return found;
}

static bool there(const char *path)
{
    struct stat st;
    return !lstat(path,&st);
}

static bool owner(void)
{
    return there(HOME_DIR "/state/billing.db") && there(HOME_DIR "/state/admin.verifier");
}

static bool identity(Identity *id)
{
    int fd=open(HOME_DIR "/tls/server.crt",O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    FILE *f=fd<0 ? NULL : fdopen(fd,"r");
    if (!f) return false;
    X509 *cert=PEM_read_X509(f,NULL,NULL,NULL);
    fclose(f);
    if (!cert) return false;
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned size=0;
    bool ok=X509_digest(cert,EVP_sha256(),hash,&size)==1 && size==32;
    for (unsigned i=0;ok && i<size;i++) sprintf(id->print+i*3,i+1<size ? "%02X:" : "%02X",hash[i]);
    struct tm end;
    ok=ok && ASN1_TIME_to_tm(X509_get0_notAfter(cert),&end)==1;
    if (ok) id->until=(long)timegm(&end);
    id->valid=X509_cmp_current_time(X509_get0_notBefore(cert))==-1 &&
        X509_cmp_current_time(X509_get0_notAfter(cert))==1;
    id->address[0]=0;
    GENERAL_NAMES *names=X509_get_ext_d2i(cert,NID_subject_alt_name,NULL,NULL);
    for (int i=0;ok && i<sk_GENERAL_NAME_num(names);i++) {
        const GENERAL_NAME *one=sk_GENERAL_NAME_value(names,i);
        if (one->type==GEN_IPADD && ASN1_STRING_length(one->d.iPAddress)==4)
            inet_ntop(AF_INET,ASN1_STRING_get0_data(one->d.iPAddress),id->address,sizeof id->address);
    }
    GENERAL_NAMES_free(names);
    X509_free(cert);
    return ok;
}

static bool plain(const char *s)
{
    return *s && strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==strlen(s);
}

static bool private_ip(const struct in_addr *a)
{
    uint32_t n=ntohl(a->s_addr);
    return n>>24==10 || n>>20==0xac1 || n>>16==0xc0a8;
}

static bool present(const char *device,const struct in_addr *want)
{
    struct ifaddrs *all=NULL;
    bool found=false;
    if (getifaddrs(&all)) return false;
    for (struct ifaddrs *i=all;i && !found;i=i->ifa_next)
        found=i->ifa_addr && i->ifa_addr->sa_family==AF_INET && (i->ifa_flags&IFF_UP) &&
            !strcmp(i->ifa_name,device) &&
            ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr==want->s_addr;
    freeifaddrs(all);
    return found;
}

/* A listener can outlive its address. Then nobody reaches it there. */
static bool serving(uid_t mine)
{
    char device[64],address[64];
    struct in_addr want;
    get("kahaf.main.management",device);
    get("kahaf.main.address",address);
    return inet_pton(AF_INET,address,&want)==1 && present(device,&want) && listening(mine);
}

/* The saved choice, and only while the router really has it. */
static bool place(Place *p)
{
    struct in_addr want;
    get("kahaf.main.management",p->management);
    get("kahaf.main.customer",p->customer);
    get("kahaf.main.address",p->address);
    if (!plain(p->management) || !plain(p->customer) || !strcmp(p->management,p->customer) ||
        inet_pton(AF_INET,p->address,&want)!=1 || !private_ip(&want) || !if_nametoindex(p->customer)) return false;
    return present(p->management,&want);
}

/* The lock lasts as long as the window. The text is "PID recovery end", and
 * "0 result 0" after it. A power cut clears /var/run and with it the window. */
static int window_file(void)
{
    return open(WINDOW_FILE,O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
}

/* A status call holds the shared lock for a moment, a window for minutes. */
static int window_take(void)
{
    int fd=window_file();
    for (int i=0;fd>=0;i++) {
        if (!flock(fd,LOCK_EX|LOCK_NB)) return fd;
        if (i==10) break;
        usleep(100000);
    }
    if (fd>=0) close(fd);
    return -1;
}

static bool window_read(int fd,long *pid,int *what,long *end)
{
    char text[64]={0};
    return pread(fd,text,sizeof text-1,0)>0 && sscanf(text,"%ld %d %ld",pid,what,end)==3;
}

static void window_write(int fd,long pid,int what,long end)
{
    char text[64];
    int n=snprintf(text,sizeof text,"%ld %d %ld\n",pid,what,end);
    if (ftruncate(fd,0) || pwrite(fd,text,(size_t)n,0)!=n) return;
}

static int fail(const char *why)
{
    printf("{\"error\":\"%s\"}\n",why);
    return 0;
}

/* Names only. The same output holds connection passwords, so it stays here. */
static void networks(void)
{
    static char text[65536];
    char *const args[]={UCI,"-q","show","network",NULL};
    const char *comma="";
    fputs(",\"networks\":[",stdout);
    if (run(args,NULL,text,sizeof text)) for (char *save,*line=strtok_r(text,"\n",&save);line;line=strtok_r(NULL,"\n",&save)) {
        char *type=strchr(line,'=');
        if (!type || strcmp(type,"=interface") || strncmp(line,"network.",8)) continue;
        *type=0;
        if (!plain(line+8) || strchr(line+8,'.') || !strcmp(line+8,"loopback")) continue;
        printf("%s\"%s\"",comma,line+8);
        comma=",";
    }
    OPENSSL_cleanse(text,sizeof text);
    putchar(']');
}

static int status(void)
{
    const struct passwd *pw=account();
    Identity id;
    long pid=0,end=0;
    int what=0,fd=window_file();
    bool open=fd>=0 && flock(fd,LOCK_SH|LOCK_NB);
    bool known=fd>=0 && window_read(fd,&pid,&what,&end);
    long left=open && known && end>now() ? end-now() : 0;
    printf("{\"clock\":%s,\"owner\":%s,\"serving\":%s",clock_ready() ? "true" : "false",
           owner() ? "true" : "false",!open && pw && serving(pw->pw_uid) ? "true" : "false");
    printf(",\"window\":\"%s\",\"left\":%ld",open ? "open" : known && !pid ? (what ? "done" : "closed") : "",left);
    if (identity(&id))
        printf(",\"certificate\":{\"fingerprint\":\"%s\",\"address\":\"%s\",\"until\":%ld,\"valid\":%s}",
               id.print,id.address,id.until,id.valid ? "true" : "false");
    fputs(",\"addresses\":[",stdout);
    struct ifaddrs *all=NULL;
    const char *comma="";
    if (!getifaddrs(&all)) for (struct ifaddrs *i=all;i;i=i->ifa_next) {
        char ip[INET_ADDRSTRLEN];
        if (!i->ifa_addr || i->ifa_addr->sa_family!=AF_INET || !(i->ifa_flags&IFF_UP) ||
            (i->ifa_flags&(IFF_LOOPBACK|IFF_POINTOPOINT)) || !plain(i->ifa_name)) continue;
        const struct in_addr *a=&((struct sockaddr_in *)i->ifa_addr)->sin_addr;
        if (!private_ip(a) || !inet_ntop(AF_INET,a,ip,sizeof ip)) continue;
        printf("%s{\"device\":\"%s\",\"address\":\"%s\"}",comma,i->ifa_name,ip);
        comma=",";
    }
    fputs("],\"devices\":[",stdout);
    comma="";
    for (struct ifaddrs *i=all;i;i=i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family!=AF_PACKET || (i->ifa_flags&IFF_LOOPBACK) || !plain(i->ifa_name)) continue;
        printf("%s\"%s\"",comma,i->ifa_name);
        comma=",";
    }
    putchar(']');
    if (all) freeifaddrs(all);
    networks();
    puts("}");
    if (fd>=0) close(fd);
    return 0;
}

static void service(const char *name,const char *action)
{
    char path[128];
    snprintf(path,sizeof path,SERVICES "%s",name);
    char *const args[]={path,(char *)action,NULL};
    run(args,NULL,NULL,0);
}

/* A private folder for our account. An existing one is only checked. */
static bool home(const struct passwd *pw)
{
    struct stat st;
    bool made=!mkdir(HOME_DIR,0700);
    int fd=open(HOME_DIR,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    bool ok=fd>=0 && (!made || !fchown(fd,pw->pw_uid,pw->pw_gid)) && !fstat(fd,&st) &&
        st.st_uid==pw->pw_uid && !(st.st_mode&0077);
    if (fd>=0) close(fd);
    return ok;
}

static int certificate(bool renew)
{
    const struct passwd *pw=account();
    Place p;
    if (!pw) return fail("failed");
    if (!clock_ready()) return fail("clock");
    if (!place(&p)) return fail("network");
    if (there(HOME_DIR "/tls")!=renew) return fail(renew ? "missing" : "exists");
    int fd=window_take();
    if (fd<0) return fail("open");
    char *const args[]={PROGRAMS "admin",renew ? "tls-rotate" : "tls-init",HOME_DIR,p.address,NULL};
    bool ok=home(pw) && finished(start(pw,args,-1));
    /* The listener reads its files once. Does nothing while the panel is off. */
    if (ok && renew) service("kahaf-https","restart");
    close(fd);
    return ok ? status() : fail("failed");
}

/* Runs on its own until the window ends. ready tells the caller once. */
static void supervise(const struct passwd *pw,Place *p,bool recover,char code[33],int fd,int ready)
{
    int feed[2],null=open("/dev/null",O_RDWR|O_CLOEXEC);
    setsid();
    if (null<0 || dup2(null,0)<0 || dup2(null,1)<0 || dup2(null,2)<0) _exit(1);
    signal(SIGPIPE,SIG_IGN);
    service("kahaf-https","stop");
    service("kahaf","stop");
    for (int i=0;i<100 && listening(0);i++) usleep(100000);
    bool done=false;
    if (!listening(0) && !pipe2(feed,O_CLOEXEC)) {
        char *const args[]={PROGRAMS "httpsd",p->management,p->customer,p->address,recover ? "recover" : "setup",NULL};
        bool fed=write(feed[1],code,32)==32;
        OPENSSL_cleanse(code,33);
        close(feed[1]);
        pid_t pid=fed ? start(pw,args,feed[0]) : -1;
        close(feed[0]);
        int state;
        pid_t gone=pid<0 ? -1 : 0;
        for (int i=0;i<50 && !gone && !listening(pw->pw_uid);i++) {
            usleep(100000);
            gone=waitpid(pid,&state,WNOHANG);
        }
        if (!gone && listening(pw->pw_uid)) {
            window_write(fd,pid,recover,now()+SECONDS);
            if (write(ready,"y",1)!=1) kill(pid,SIGTERM);
            close(ready);
            done=finished(pid);
        } else if (!gone) {
            kill(pid,SIGTERM);
            finished(pid);
        }
    }
    window_write(fd,0,done,0);
    /* The options decide what runs. After a restart of the router too. */
    service("kahaf","restart");
    service("kahaf-https","restart");
    _exit(0);
}

static int password(bool recover)
{
    const struct passwd *pw=account();
    unsigned char raw[16];
    char code[33];
    int ready[2];
    Place p;
    Identity id;
    if (!pw) return fail("failed");
    if (!clock_ready()) return fail("clock");
    if (!place(&p)) return fail("network");
    if (!identity(&id) || !id.valid || strcmp(id.address,p.address)) return fail("certificate");
    if (owner()!=recover) return fail(recover ? "missing" : "exists");
    int fd=window_take();
    if (fd<0) return fail("open");
    if (getrandom(raw,sizeof raw,0)!=sizeof raw || pipe2(ready,O_CLOEXEC)) return fail("failed");
    for (int i=0;i<16;i++) sprintf(code+i*2,"%02x",raw[i]);
    fflush(stdout);
    pid_t pid=fork();
    if (!pid) {
        close(ready[0]);
        supervise(pw,&p,recover,code,fd,ready[1]);
    }
    close(ready[1]);
    close(fd);
    char answer=0;
    bool ok=pid>0 && read(ready[0],&answer,1)==1 && answer=='y';
    close(ready[0]);
    /* Shown once. It is not stored and not in any argument list. */
    if (ok) printf("{\"code\":\"%s\",\"address\":\"%s\",\"left\":%d}\n",code,p.address,SECONDS);
    OPENSSL_cleanse(code,sizeof code);
    OPENSSL_cleanse(raw,sizeof raw);
    return ok ? 0 : fail("failed");
}

static int cancel(void)
{
    long pid,end;
    int what,fd=window_file();
    char path[64],program[128]={0};
    bool ok=fd>=0 && flock(fd,LOCK_SH|LOCK_NB) && window_read(fd,&pid,&what,&end) && pid>1;
    if (ok) {
        snprintf(path,sizeof path,"/proc/%ld/exe",pid);
        ok=readlink(path,program,sizeof program-1)>0 && !strcmp(program,PROGRAMS "httpsd") && !kill((pid_t)pid,SIGTERM);
        /* The panel is back before the answer. */
        for (int i=0;ok && i<200 && flock(fd,LOCK_SH|LOCK_NB);i++) usleep(100000);
    }
    if (fd>=0) close(fd);
    return ok ? status() : fail("closed");
}

/* Our account owns fd and nobody else can open it. Counts what changed. */
static bool take(int fd,const struct stat *st,const struct passwd *pw,unsigned *changed)
{
    if (st->st_uid==pw->pw_uid && st->st_gid==pw->pw_gid && !(st->st_mode&0077)) return true;
    (*changed)++;
    return !fchown(fd,pw->pw_uid,pw->pw_gid) && !fchmod(fd,st->st_mode&0700);
}

/* Takes over dir. Links and special files are left alone: a file with a second
 * name may belong to something outside this folder. */
static bool take_all(int dir,const struct passwd *pw,unsigned *changed,int depth)
{
    struct stat st;
    DIR *list=fdopendir(dir);
    if (!list) {
        close(dir);
        return false;
    }
    bool ok=depth<8;
    for (struct dirent *e;ok && (e=readdir(list));) {
        if (!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")) continue;
        if (fstatat(dirfd(list),e->d_name,&st,AT_SYMLINK_NOFOLLOW)) {
            ok=errno==ENOENT;
            continue;
        }
        if (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) continue;
        int fd=openat(dirfd(list),e->d_name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
        if (fd<0) {
            ok=errno==ENOENT;
            continue;
        }
        ok=!fstat(fd,&st);
        if (ok && S_ISDIR(st.st_mode)) {
            ok=take_all(fd,pw,changed,depth+1);
            continue;
        }
        if (ok && S_ISREG(st.st_mode) && st.st_nlink==1) ok=take(fd,&st,pw,changed);
        close(fd);
    }
    ok=ok && !fstat(dirfd(list),&st) && take(dirfd(list),&st,pw,changed);
    closedir(list);
    return ok;
}

/* An OpenWrt backup holds files but no folders. Its restore creates the private
 * folders for root, and our programs could not open them any more. The service
 * calls this before it starts them. LuCI cannot: rpcd only says list or call. */
static int repair(void)
{
    const struct passwd *pw=account();
    unsigned changed=0;
    int dir=open(HOME_DIR,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (dir<0) return errno==ENOENT ? 0 : 1;
    if (!pw) {
        /* An older /etc/passwd came back over the installed package. */
        puts("The account kahaf is missing. Install the package again.");
        close(dir);
        return 1;
    }
    bool ok=take_all(dir,pw,&changed,0);
    if (changed) printf("Private folder given back to its account, %u entries\n",changed);
    return ok ? 0 : 1;
}

int main(int argc,char **argv)
{
    umask(0077);
    if (geteuid()) return 1;
    if (argc==2 && !strcmp(argv[1],"repair")) return repair();
    if (argc==2 && !strcmp(argv[1],"list")) {
        puts("{\"status\":{},\"certificate\":{},\"renew\":{},\"password\":{},\"recover\":{},\"cancel\":{}}");
        return 0;
    }
    if (argc!=3 || strcmp(argv[1],"call")) return 1;
    if (!strcmp(argv[2],"status")) return status();
    if (!strcmp(argv[2],"certificate")) return certificate(false);
    if (!strcmp(argv[2],"renew")) return certificate(true);
    if (!strcmp(argv[2],"password")) return password(false);
    if (!strcmp(argv[2],"recover")) return password(true);
    if (!strcmp(argv[2],"cancel")) return cancel();
    return 1;
}
