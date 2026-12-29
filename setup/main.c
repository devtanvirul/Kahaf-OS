/* First setup and password reset for the owner, started from LuCI.
 * rpcd runs this as root, once per call, only for a signed-in LuCI user with
 * the kahaf access group. No call takes a value: the networks and the address
 * come from /etc/config/kahaf. Only join, remote, leave, luci_on and luci_off
 * change options: those of the owner's way from outside, in kahaf, zerotier
 * and one firewall rule. */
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
#include <shadow.h>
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
/* The owner's own certificate authority. Without this folder every certificate
 * signs itself. */
#define AUTHORITY HOME_DIR "/ca"
/* The ZeroTier package and the one network interface it makes for us. */
#ifndef TUNNEL
#define TUNNEL "ztkahaf"
#endif
#ifndef TUNNEL_DIR
#define TUNNEL_DIR "/etc/kahaf-zerotier"
#endif
/* LuCI through that interface: a web server of its own, HTTPS only. */
#ifndef LUCI_PORT
#define LUCI_PORT "8444"
#endif
#ifndef UHTTPD
#define UHTTPD "/usr/sbin/uhttpd"
#endif
#ifndef NFT
#define NFT "/usr/sbin/nft"
#endif
#ifndef SHADOW_FILE
#define SHADOW_FILE "/etc/shadow"
#endif
/* When the last automatic renewal failed. Gone with the next good one. */
#ifndef RENEWAL_FILE
#define RENEWAL_FILE "/var/run/kahaf-renewal"
#endif
#ifndef HOUR
#define HOUR 3600
#endif
/* Certificates are renewed when less than this is left. */
enum { SECONDS=300, RENEW_BEFORE=45*86400 };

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

/* Someone listens on this port. mine: and it is our account.
 * where: and on this IPv4 address. */
static bool listens(unsigned long number,uid_t mine,const struct in_addr *where)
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
            found=port && strtoul(port+1,NULL,16)==number && (!mine || uid==mine) &&
                (!where || (!i && strtoul(local,NULL,16)==where->s_addr));
        }
        fclose(f);
    }
    return found;
}

static bool listening(uid_t mine,const struct in_addr *where)
{
    return listens(PORT,mine,where);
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

static X509 *read_certificate(const char *file)
{
    int fd=open(file,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    FILE *f=fd<0 ? NULL : fdopen(fd,"r");
    if (!f) return NULL;
    X509 *cert=PEM_read_X509(f,NULL,NULL,NULL);
    fclose(f);
    return cert;
}

static bool identity(const char *file,Identity *id)
{
    X509 *cert=read_certificate(file);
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
static bool serving(uid_t mine,bool remote)
{
    char device[64],address[64];
    struct in_addr want;
    if (remote) strcpy(device,TUNNEL);
    else get("kahaf.main.management",device);
    get(remote ? "kahaf.main.remote_address" : "kahaf.main.address",address);
    return inet_pton(AF_INET,address,&want)==1 && present(device,&want) && listening(mine,&want);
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

/* The private address that the owner's ZeroTier network gave this router, or
 * "". The saved one is kept as long as it is there. */
static void tunnel(char out[INET_ADDRSTRLEN])
{
    char saved[64],panel[64],one[INET_ADDRSTRLEN];
    struct ifaddrs *all=NULL;
    out[0]=0;
    get("kahaf.main.remote_address",saved);
    get("kahaf.main.address",panel);
    if (getifaddrs(&all)) return;
    for (struct ifaddrs *i=all;i;i=i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family!=AF_INET || !(i->ifa_flags&IFF_UP) || strcmp(i->ifa_name,TUNNEL)) continue;
        const struct in_addr *a=&((struct sockaddr_in *)i->ifa_addr)->sin_addr;
        if (!private_ip(a) || !inet_ntop(AF_INET,a,one,sizeof one) || !strcmp(one,panel)) continue;
        if (!out[0] || !strcmp(one,saved)) strcpy(out,one);
    }
    freeifaddrs(all);
}

/* LuCI signs root in with this password, and without one it asks for none. */
static bool root_password(void)
{
    FILE *f=fopen(SHADOW_FILE,"re");
    bool found=false;
    if (!f) return false;
    for (struct spwd *one;!found && (one=fgetspent(f));)
        found=!strcmp(one->sp_namp,"root") && one->sp_pwdp && one->sp_pwdp[0] && !strchr("!*",one->sp_pwdp[0]);
    fclose(f);
    return found;
}

static bool chosen(const char *key)
{
    char value[64];
    get(key,value);
    return !strcmp(value,"1");
}

/* LuCI answers in the tunnel right now. */
static bool luci_serving(void)
{
    char address[64];
    struct in_addr want;
    get("kahaf.main.remote_address",address);
    return inet_pton(AF_INET,address,&want)==1 && present(TUNNEL,&want) && listens(strtoul(LUCI_PORT,NULL,10),0,&want);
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

/* When a certificate was last renewed without the owner, and when that last
 * failed. 0 is never. */
static void show_renewal(void)
{
    char last[64],text[32]={0};
    long failed=0;
    int fd=open(RENEWAL_FILE,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    get("kahaf.main.renewed",last);
    if (fd>=0) {
        if (read(fd,text,sizeof text-1)<=0 || sscanf(text,"%ld",&failed)!=1) failed=0;
        close(fd);
    }
    if (!last[0] || strspn(last,"0123456789")!=strlen(last) || strlen(last)>12) strcpy(last,"0");
    printf(",\"renewal\":{\"last\":%s,\"failed\":%ld}",last,failed);
}

static void show(const char *name,const Identity *id)
{
    printf(",\"%s\":{\"fingerprint\":\"%s\",\"address\":\"%s\",\"until\":%ld,\"valid\":%s}",
           name,id->print,id->address,id->until,id->valid ? "true" : "false");
}

static bool signed_by(X509 *authority,const char *file)
{
    X509 *cert=read_certificate(file);
    bool ok=cert && X509_verify(cert,X509_get0_pubkey(authority))==1;
    X509_free(cert);
    return ok;
}

/* The addresses that the owner's authority may vouch for, and which of the two
 * certificates it has signed. */
static void show_authority(void)
{
    const char *file=AUTHORITY "/server.crt",*comma="";
    Identity id;
    X509 *cert=read_certificate(file);
    if (cert && identity(file,&id)) {
        printf(",\"authority\":{\"fingerprint\":\"%s\",\"until\":%ld,\"home\":%s,\"remote\":%s,\"covers\":[",id.print,id.until,
               signed_by(cert,HOME_DIR "/tls/server.crt") ? "true" : "false",signed_by(cert,HOME_DIR "/remote/tls/server.crt") ? "true" : "false");
        NAME_CONSTRAINTS *limit=X509_get_ext_d2i(cert,NID_name_constraints,NULL,NULL);
        for (int i=0;limit && i<sk_GENERAL_SUBTREE_num(limit->permittedSubtrees);i++) {
            const GENERAL_NAME *one=sk_GENERAL_SUBTREE_value(limit->permittedSubtrees,i)->base;
            char ip[INET_ADDRSTRLEN];
            if (one->type!=GEN_IPADD || ASN1_STRING_length(one->d.iPAddress)!=8 ||
                !inet_ntop(AF_INET,ASN1_STRING_get0_data(one->d.iPAddress),ip,sizeof ip)) continue;
            printf("%s\"%s\"",comma,ip);
            comma=",";
        }
        fputs("]}",stdout);
        NAME_CONSTRAINTS_free(limit);
    }
    X509_free(cert);
}

/* The ZeroTier network that the owner entered: 16 hex digits. */
static bool wanted(char id[64])
{
    get("kahaf.main.remote_network",id);
    return strlen(id)==16 && strspn(id,"0123456789abcdef")==16;
}

static void show_tunnel(void)
{
    char id[64],now[64],on[64],node[64],address[INET_ADDRSTRLEN];
    bool installed=!access(SERVICES "zerotier",X_OK);
    get("zerotier.kahaf.id",now);
    get("zerotier.global.enabled",on);
    /* The public number of this router in ZeroTier is the start of its key.
     * No more than that leaves this function. */
    get("zerotier.global.secret",node);
    node[strspn(node,"0123456789abcdef")]=0;
    tunnel(address);
    printf(",\"tunnel\":{\"installed\":%s,\"joined\":%s,\"node\":\"%s\",\"address\":\"%s\"}",installed ? "true" : "false",
           installed && wanted(id) && !strcmp(id,now) && !strcmp(on,"1") ? "true" : "false",strlen(node)==10 ? node : "",address);
    OPENSSL_cleanse(node,sizeof node);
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
           owner() ? "true" : "false",!open && pw && serving(pw->pw_uid,false) ? "true" : "false");
    printf(",\"remote\":%s",!open && pw && serving(pw->pw_uid,true) ? "true" : "false");
    printf(",\"window\":\"%s\",\"left\":%ld",open ? "open" : known && !pid ? (what ? "done" : "closed") : "",left);
    if (identity(HOME_DIR "/tls/server.crt",&id)) show("certificate",&id);
    if (identity(HOME_DIR "/remote/tls/server.crt",&id)) show("remote_certificate",&id);
    show_authority();
    show_renewal();
    show_tunnel();
    /* Not off before nothing answers there any more. */
    bool answering=luci_serving();
    printf(",\"luci\":{\"on\":%s,\"serving\":%s,\"password\":%s}",answering || chosen("kahaf.main.remote_luci") ? "true" : "false",
           answering ? "true" : "false",root_password() ? "true" : "false");
    fputs(",\"addresses\":[",stdout);
    struct ifaddrs *all=NULL;
    const char *comma="";
    if (!getifaddrs(&all)) for (struct ifaddrs *i=all;i;i=i->ifa_next) {
        char ip[INET_ADDRSTRLEN];
        if (!i->ifa_addr || i->ifa_addr->sa_family!=AF_INET || !(i->ifa_flags&IFF_UP) ||
            (i->ifa_flags&(IFF_LOOPBACK|IFF_POINTOPOINT)) || !plain(i->ifa_name) || !strcmp(i->ifa_name,TUNNEL)) continue;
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
static bool home(const char *path,const struct passwd *pw)
{
    struct stat st;
    bool made=!mkdir(path,0700);
    int fd=open(path,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    bool ok=fd>=0 && (!made || !fchown(fd,pw->pw_uid,pw->pw_gid)) && !fstat(fd,&st) &&
        st.st_uid==pw->pw_uid && !(st.st_mode&0077);
    if (fd>=0) close(fd);
    return ok;
}

static bool batch(const char *lines)
{
    char *const args[]={UCI,"-q","batch",NULL};
    return run(args,lines,NULL,0);
}

static bool put(int dir,const char *name,const char *text)
{
    int fd=openat(dir,name,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    ssize_t size=(ssize_t)strlen(text);
    bool ok=write(fd,text,(size_t)size)==size && !fsync(fd);
    return !close(fd) && ok;
}

/* Another ZeroTier network that somebody set up here. Not the public test
 * network "earth", which the package brings as its example. */
static int foreign(bool *example)
{
    static char text[16384];
    char *const args[]={UCI,"-q","show","zerotier",NULL};
    int others=0;
    *example=false;
    if (!run(args,NULL,text,sizeof text)) return -1;
    for (char *save,*line=strtok_r(text,"\n",&save);line;line=strtok_r(NULL,"\n",&save)) {
        if (!strcmp(line,"zerotier.earth.id='8056c2e21c000001'")) *example=true;
        char *type=strchr(line,'=');
        if (type && !strcmp(type,"=network") && strncmp(line,"zerotier.kahaf=",15) && strncmp(line,"zerotier.earth=",15)) others++;
        if (!strncmp(line,"zerotier.earth.id=",18) && !*example) others++;
    }
    OPENSSL_cleanse(text,sizeof text);
    return others;
}

/* Joins the owner's network and nothing else. ZeroTier then waits until the
 * owner approves this router there. It gets no default route, no public
 * routes and no name servers from outside, asks no other router to open a
 * port, and leaves the bridges of this router alone. */
static int join(void)
{
    char id[64],on[64],text[1024];
    bool example;
    if (access(SERVICES "zerotier",X_OK)) return fail("package");
    get("kahaf.main.remote",on);
    if (strcmp(on,"1") || !wanted(id)) return fail("network");
    if (unsaved("zerotier")) return fail("unsaved");
    int others=foreign(&example);
    if (others) return fail(others<0 ? "failed" : "other");
    int fd=window_take();
    if (fd<0) return fail("open");
    struct stat st;
    mkdir(TUNNEL_DIR,0700);
    int dir=open(TUNNEL_DIR,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    bool ok=dir>=0 && !fstat(dir,&st) && !st.st_uid && !(st.st_mode&0022);
    snprintf(text,sizeof text,"%s=" TUNNEL "\n",id);
    ok=ok && put(dir,"devicemap",text) &&
        put(dir,"local.conf","{\"settings\":{\"portMappingEnabled\":false,\"interfacePrefixBlacklist\":[\"br-\"]}}\n");
    if (dir>=0) close(dir);
    snprintf(text,sizeof text,"%sset zerotier.global=zerotier\nset zerotier.global.enabled='1'\n"
        "set zerotier.global.config_path='" TUNNEL_DIR "'\nset zerotier.global.copy_config_path='1'\n"
        "set zerotier.kahaf=network\nset zerotier.kahaf.id='%s'\nset zerotier.kahaf.allow_managed='1'\n"
        "set zerotier.kahaf.allow_global='0'\nset zerotier.kahaf.allow_default='0'\nset zerotier.kahaf.allow_dns='0'\n"
        "commit zerotier\n",example ? "delete zerotier.earth\n" : "",id);
    ok=ok && batch(text);
    if (ok) {
        service("kahaf-tunnel","start");
        service("zerotier","enable");
        service("zerotier","restart");
    }
    close(fd);
    return ok ? status() : fail("failed");
}

/* Closes LuCI in the tunnel: the web server first, then its rule. */
static bool luci_close(void)
{
    char name[64];
    bool ok=batch("set kahaf.main.remote_luci='0'\ncommit kahaf\n");
    service("kahaf-luci","stop");
    /* procd asks the server to end and does not wait for it. */
    for (int i=0;i<50 && luci_serving();i++) usleep(100000);
    get("firewall.kahaf_remote_luci.name",name);
    if (name[0]) {
        ok=batch("delete firewall.kahaf_remote_luci\ncommit firewall\n") && ok;
        service("firewall","reload");
    }
    return ok;
}

/* The way to customer routers, which the panel opens (control/reach.c). */
static bool customers_close(void)
{
    char name[64];
    get("firewall.kahaf_remote_customers.name",name);
    if (!name[0]) return true;
    bool ok=batch("delete firewall.kahaf_remote_customers\ncommit firewall\n");
    service("firewall","reload");
    return ok;
}

/* Works whatever else is open or unsaved: closing must never have to wait. */
static int luci_off(void)
{
    return luci_close() ? status() : fail("failed");
}

/* LuCI in the owner's tunnel, once the panel is there. The zone has to be as
 * we wrote it: everything that is not named by a rule stays closed. */
static int luci_on(void)
{
    char address[INET_ADDRSTRLEN],saved[64],name[64],input[64];
    struct in_addr want;
    Identity id;
    if (!root_password()) return fail("root");
    tunnel(address);
    if (!address[0]) return fail("approval");
    get("kahaf.main.remote_address",saved);
    if (!chosen("kahaf.main.remote") || strcmp(saved,address) || inet_pton(AF_INET,address,&want)!=1 ||
        !identity(HOME_DIR "/remote/tls/server.crt",&id) || !id.valid || strcmp(id.address,address)) return fail("remote");
    get("firewall.kahaf_remote.name",name);
    get("firewall.kahaf_remote.input",input);
    if (strcmp(name,"kremote") || strcmp(input,"REJECT")) return fail("zone");
    if (unsaved("kahaf") || unsaved("firewall")) return fail("unsaved");
    int fd=window_take();
    if (fd<0) return fail("open");
    bool ok=batch("set firewall.kahaf_remote_luci=rule\nset firewall.kahaf_remote_luci.name='Kahaf-LuCI-ZeroTier'\n"
        "set firewall.kahaf_remote_luci.src='kremote'\nset firewall.kahaf_remote_luci.proto='tcp'\n"
        "set firewall.kahaf_remote_luci.family='ipv4'\nset firewall.kahaf_remote_luci.dest_port='" LUCI_PORT "'\n"
        "set firewall.kahaf_remote_luci.target='ACCEPT'\ncommit firewall\n"
        "set kahaf.main.remote_luci='1'\ncommit kahaf\n");
    if (ok) {
        service("kahaf-luci","restart");
        service("firewall","reload");
        for (int i=0;i<50 && !luci_serving();i++) usleep(100000);
        ok=luci_serving();
    }
    /* Half open is closed again. */
    if (!ok) luci_close();
    close(fd);
    return ok ? status() : fail("luci");
}

/* The web server of the service kahaf-luci. It waits for the tunnel, which can
 * come minutes after the start of the router, and becomes uhttpd then. Its
 * socket is bound to the address. The table keeps out whoever reaches that
 * address over another network, whatever the zones of the firewall say. */
static int luci(void)
{
    char address[64],listen[80];
    struct in_addr want;
    get("kahaf.main.remote_address",address);
    if (!chosen("kahaf.main.remote") || !chosen("kahaf.main.remote_luci") || inet_pton(AF_INET,address,&want)!=1 || !private_ip(&want)) return 1;
    while (!present(TUNNEL,&want)) sleep(2);
    if (!root_password()) {
        fputs("Not started: LuCI from outside needs a router password\n",stderr);
        return 1;
    }
    char *const rules[]={NFT,"-f","/proc/self/fd/0",NULL};
    if (!run(rules,"add table inet kahaf_luci\ndelete table inet kahaf_luci\ntable inet kahaf_luci {\n"
        " chain input {\n  type filter hook input priority -10; policy accept;\n"
        "  iifname != { \"" TUNNEL "\", \"lo\" } tcp dport " LUCI_PORT " reject with tcp reset\n }\n}\n",NULL,0)) {
        fputs("Not started: the rule that keeps other networks out of LuCI\n",stderr);
        return 1;
    }
    snprintf(listen,sizeof listen,"%s:" LUCI_PORT,address);
    char *const args[]={UHTTPD,"-f","-h","/www","-r","OpenWrt","-x","/cgi-bin","-t","60","-T","30","-k","20","-A","1","-n","3","-N","30",
        "-C",HOME_DIR "/remote/tls/server.crt","-K",HOME_DIR "/remote/tls/server.key","-s",listen,NULL};
    char *const env[]={"PATH=/usr/sbin:/usr/bin:/sbin:/bin",NULL};
    umask(0022);
    execve(args[0],args,env);
    return 1;
}

/* Ends the way from outside at once. The entry of the network stays, for a
 * later time, and so does everything of another owner of this package. */
static int leave(void)
{
    char id[64];
    bool installed=!access(SERVICES "zerotier",X_OK);
    if (unsaved("kahaf") || (installed && unsaved("zerotier"))) return fail("unsaved");
    int fd=window_take();
    if (fd<0) return fail("open");
    bool ok=luci_close();
    ok=customers_close() && ok && batch("set kahaf.main.remote='0'\ncommit kahaf\n");
    get("zerotier.kahaf.id",id);
    if (ok) service("kahaf-https","restart");
    if (ok && installed && id[0]) {
        service("zerotier","stop");
        ok=batch("set zerotier.global.enabled='0'\ndelete zerotier.kahaf\ncommit zerotier\n");
    }
    close(fd);
    return ok ? status() : fail("failed");
}

/* A key and a certificate for one address, by our account. The folder of a pair
 * that is there is replaced in one step, so the old one stays if this fails. */
static bool make(const struct passwd *pw,const char *folder,const char *address)
{
    char tls[128];
    snprintf(tls,sizeof tls,"%s/tls",folder);
    char *const args[]={PROGRAMS "admin",there(tls) ? "tls-rotate" : "tls-init",(char *)folder,(char *)address,
                        there(AUTHORITY) ? AUTHORITY : NULL,NULL};
    /* The upper folder must be ours first. Nobody else can then put a link in it. */
    return home(HOME_DIR,pw) && home(folder,pw) && finished(start(pw,args,-1));
}

/* A new certificate for the tunnel each time, also when its address is new. */
static int remote(void)
{
    const struct passwd *pw=account();
    char address[INET_ADDRSTRLEN],text[128];
    Place p;
    if (!pw) return fail("failed");
    if (!clock_ready()) return fail("clock");
    if (!place(&p)) return fail("network");
    if (!there(HOME_DIR "/tls")) return fail("certificate");
    tunnel(address);
    if (!address[0]) return fail("approval");
    if (unsaved("kahaf")) return fail("unsaved");
    int fd=window_take();
    if (fd<0) return fail("open");
    snprintf(text,sizeof text,"set kahaf.main.remote_address='%s'\ncommit kahaf\n",address);
    bool ok=make(pw,HOME_DIR "/remote",address) && batch(text);
    if (ok) {
        service("kahaf-https","restart");
        if (chosen("kahaf.main.remote_luci")) service("kahaf-luci","restart");
    }
    close(fd);
    return ok ? status() : fail("failed");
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
    bool ok=make(pw,HOME_DIR,p.address);
    /* The listener reads its files once. Does nothing while the panel is off. */
    if (ok && renew) service("kahaf-https","restart");
    close(fd);
    return ok ? status() : fail("failed");
}

/* Both certificates again, and the listeners with them. */
static bool make_both(const struct passwd *pw,const char *own,const char *far)
{
    bool one=make(pw,HOME_DIR,own),two=!far || make(pw,HOME_DIR "/remote",far);
    service("kahaf-https","restart");
    if (far && chosen("kahaf.main.remote_luci")) service("kahaf-luci","restart");
    return one && two;
}

/* The owner's own authority, which ends the browser warnings on every device
 * that has its certificate. It may vouch for the addresses of the panel at home
 * and in the tunnel and for nothing else, so a new address needs a new one. */
static int authority(bool wanted)
{
    const struct passwd *pw=account();
    Place p;
    Identity far;
    if (!pw) return fail("failed");
    if (!clock_ready()) return fail("clock");
    if (!place(&p)) return fail("network");
    if (!there(HOME_DIR "/tls")) return fail("certificate");
    if (!wanted && !there(AUTHORITY)) return fail("missing");
    int fd=window_take();
    if (fd<0) return fail("open");
    char *remote=chosen("kahaf.main.remote") && identity(HOME_DIR "/remote/tls/server.crt",&far) && far.address[0] ? far.address : NULL;
    char *const on[]={PROGRAMS "admin",there(AUTHORITY) ? "ca-rotate" : "ca-init",HOME_DIR,p.address,remote,NULL};
    char *const off[]={PROGRAMS "admin","ca-end",HOME_DIR,NULL};
    bool ok=home(HOME_DIR,pw) && finished(start(pw,wanted ? on : off,-1)) && make_both(pw,p.address,remote);
    close(fd);
    return ok ? status() : fail("failed");
}

static bool due(const char *file,Identity *id)
{
    return identity(file,id) && id->address[0] && id->until-(long)time(NULL)<RENEW_BEFORE;
}

/* One look at the certificates of the home panel and of the tunnel, which LuCI
 * from outside shares. Returns the seconds until the next look. */
static unsigned tend(void)
{
    const struct passwd *pw=account();
    Identity own,far;
    char text[96];
    if (!pw) return HOUR;
    if (!clock_ready()) return HOUR/60;
    bool first=due(HOME_DIR "/tls/server.crt",&own);
    bool second=chosen("kahaf.main.remote") && due(HOME_DIR "/remote/tls/server.crt",&far);
    if (!first && !second) {
        unlink(RENEWAL_FILE);
        return 6*HOUR;
    }
    /* The owner is choosing a password with the certificate on the screen. */
    int fd=window_take();
    if (fd<0) return HOUR/6;
    bool one=first && make(pw,HOME_DIR,own.address),two=second && make(pw,HOME_DIR "/remote",far.address);
    bool ok=one==first && two==second;
    long stamp=(long)time(NULL);
    if (one || two) {
        snprintf(text,sizeof text,"set kahaf.main.renewed='%ld'\ncommit kahaf\n",stamp);
        batch(text);
        service("kahaf-https","restart");
        if (two && chosen("kahaf.main.remote_luci")) service("kahaf-luci","restart");
        fputs("Certificate renewed\n",stderr);
    }
    if (ok) unlink(RENEWAL_FILE);
    else {
        int mark=open(RENEWAL_FILE,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
        snprintf(text,sizeof text,"%ld\n",stamp);
        if (mark<0 || write(mark,text,strlen(text))<0) fputs("Cannot note the failed renewal\n",stderr);
        if (mark>=0) close(mark);
        fputs("A certificate could not be renewed. The old one stays. Next attempt in an hour\n",stderr);
    }
    close(fd);
    return ok ? 6*HOUR : HOUR;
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
    for (int i=0;i<100 && listening(0,NULL);i++) usleep(100000);
    bool done=false;
    if (!listening(0,NULL) && !pipe2(feed,O_CLOEXEC)) {
        char *const args[]={PROGRAMS "httpsd",p->management,p->customer,p->address,recover ? "recover" : "setup",NULL};
        bool fed=write(feed[1],code,32)==32;
        OPENSSL_cleanse(code,33);
        close(feed[1]);
        pid_t pid=fed ? start(pw,args,feed[0]) : -1;
        close(feed[0]);
        int state;
        pid_t gone=pid<0 ? -1 : 0;
        for (int i=0;i<50 && !gone && !listening(pw->pw_uid,NULL);i++) {
            usleep(100000);
            gone=waitpid(pid,&state,WNOHANG);
        }
        if (!gone && listening(pw->pw_uid,NULL)) {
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
    if (!identity(HOME_DIR "/tls/server.crt",&id) || !id.valid || strcmp(id.address,p.address)) return fail("certificate");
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
    if (argc==2 && !strcmp(argv[1],"luci")) return luci();
    if (argc==2 && !strcmp(argv[1],"renewal")) for (;;) {
        unsigned rest=tend();
        sleep(rest ? rest : 1);
    }
    if (argc==2 && !strcmp(argv[1],"list")) {
        puts("{\"status\":{},\"certificate\":{},\"renew\":{},\"password\":{},\"recover\":{},\"cancel\":{},\"remote\":{},\"join\":{},\"leave\":{},\"luci_on\":{},\"luci_off\":{},\"trust\":{},\"distrust\":{}}");
        return 0;
    }
    if (argc!=3 || strcmp(argv[1],"call")) return 1;
    if (!strcmp(argv[2],"status")) return status();
    if (!strcmp(argv[2],"certificate")) return certificate(false);
    if (!strcmp(argv[2],"renew")) return certificate(true);
    if (!strcmp(argv[2],"password")) return password(false);
    if (!strcmp(argv[2],"recover")) return password(true);
    if (!strcmp(argv[2],"cancel")) return cancel();
    if (!strcmp(argv[2],"remote")) return remote();
    if (!strcmp(argv[2],"join")) return join();
    if (!strcmp(argv[2],"leave")) return leave();
    if (!strcmp(argv[2],"luci_on")) return luci_on();
    if (!strcmp(argv[2],"luci_off")) return luci_off();
    if (!strcmp(argv[2],"trust")) return authority(true);
    if (!strcmp(argv[2],"distrust")) return authority(false);
    return 1;
}
