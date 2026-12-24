/* Explicit offline TLS identity creation. Never called by init or a web route.
 * Caller holds the private parent lock and has changed into that directory. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <errno.h>
#include <stdlib.h>
#include <linux/fs.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509v3.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* A certificate without an end does not exist. Apple's limit for one that no
 * public authority signed is 825 days, Chrome has none. See openwrt/HTTPS.md. */
#ifndef VALID_DAYS
#define VALID_DAYS 820L
#endif

/* The owner installs the authority by hand, so it should outlast the router. */
#ifndef AUTHORITY_DAYS
#define AUTHORITY_DAYS 7300L
#endif

typedef struct { EVP_PKEY *key; X509 *cert; } Pair;

/* issuer is the certificate itself where nobody else signs it. */
static bool extension(X509 *cert,X509 *issuer,int nid,const char *value)
{
    X509V3_CTX ctx;
    X509V3_set_ctx(&ctx,issuer,cert,NULL,NULL,0);
    X509_EXTENSION *ext=X509V3_EXT_conf_nid(NULL,&ctx,nid,value);
    bool ok=ext && X509_add_ext(cert,ext,-1)==1;
    X509_EXTENSION_free(ext);
    return ok;
}

static bool private_ip(const char *ip)
{
    struct in_addr v4;
    struct in6_addr v6;
    if (inet_pton(AF_INET,ip,&v4)==1) {
        uint32_t n=ntohl(v4.s_addr);
        return n>>24==10 || n>>20==0xac1 || n>>16==0xc0a8;
    }
    return inet_pton(AF_INET6,ip,&v6)==1 && (v6.s6_addr[0]&0xfe)==0xfc;
}

/* What every certificate of ours starts with. */
static bool blank(X509 *cert,EVP_PKEY *key,const char *title,long days)
{
    unsigned char serial[16];
    if (RAND_bytes(serial,sizeof serial)!=1) return false;
    serial[0]=(serial[0]&0x7f)|0x01;
    BIGNUM *bn=BN_bin2bn(serial,sizeof serial,NULL);
    bool ok=bn && BN_to_ASN1_INTEGER(bn,X509_get_serialNumber(cert));
    BN_free(bn);
    X509_NAME *name=X509_get_subject_name(cert);
    return ok && name && X509_set_version(cert,2)==1 &&
        X509_NAME_add_entry_by_txt(name,"CN",MBSTRING_ASC,(const unsigned char *)title,-1,-1,0)==1 &&
        X509_set_pubkey(cert,key)==1 &&
        X509_gmtime_adj(X509_getm_notBefore(cert),-300) &&
        X509_gmtime_adj(X509_getm_notAfter(cert),days*86400);
}

/* Without an authority the certificate signs itself. */
static bool issue(X509 *cert,EVP_PKEY *key,const char *ip,const Pair *by)
{
    char san[INET6_ADDRSTRLEN+4];
    if (strlen(ip)>=INET6_ADDRSTRLEN || !private_ip(ip)) return false;
    snprintf(san,sizeof san,"IP:%s",ip);
    X509 *issuer=by ? by->cert : cert;
    EVP_PKEY *signer=by ? by->key : key;
    return blank(cert,key,"Kahaf private administration",VALID_DAYS) &&
        X509_set_issuer_name(cert,X509_get_subject_name(issuer))==1 &&
        extension(cert,issuer,NID_basic_constraints,"critical,CA:FALSE") &&
        extension(cert,issuer,NID_key_usage,"critical,digitalSignature") &&
        extension(cert,issuer,NID_ext_key_usage,"serverAuth") &&
        extension(cert,issuer,NID_subject_alt_name,san) &&
        (!by || extension(cert,issuer,NID_authority_key_identifier,"keyid:always")) &&
        X509_sign(cert,signer,EVP_sha256())>0 && X509_verify(cert,signer)==1 &&
        X509_check_ip_asc(cert,ip,0)==1;
}

/* An authority that can vouch for these addresses and for nothing else: one
 * name that cannot exist takes the place of all names. Whoever steals its key
 * gains no other site. Not marked critical, so that a device that does not
 * know the limit still accepts the certificate. See openwrt/HTTPS.md. */
static bool vouch(X509 *cert,EVP_PKEY *key,const char *const ips[],int count)
{
    char title[64],limit[256]="permitted;DNS:kahaf.invalid";
    for (int i=0;i<count;i++) {
        struct in_addr v4;
        size_t n=strlen(limit);
        if (inet_pton(AF_INET,ips[i],&v4)!=1 || !private_ip(ips[i])) return false;
        snprintf(limit+n,sizeof limit-n,",permitted;IP:%s/255.255.255.255",ips[i]);
    }
    snprintf(title,sizeof title,"Kahaf router %s",ips[0]);
    return blank(cert,key,title,AUTHORITY_DAYS) &&
        X509_set_issuer_name(cert,X509_get_subject_name(cert))==1 &&
        extension(cert,cert,NID_basic_constraints,"critical,CA:TRUE,pathlen:0") &&
        extension(cert,cert,NID_key_usage,"critical,keyCertSign") &&
        extension(cert,cert,NID_subject_key_identifier,"hash") &&
        extension(cert,cert,NID_name_constraints,limit) &&
        X509_sign(cert,key,EVP_sha256())>0 && X509_verify(cert,key)==1;
}

static bool save(int dir,const char *name,EVP_PKEY *key,X509 *cert)
{
    int fd=openat(dir,name,O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600);
    if (fd<0) return false;
    FILE *f=fdopen(fd,"w");
    if (!f) { close(fd); return false; }
    int wrote=cert ? PEM_write_X509(f,cert) :
        PEM_write_PrivateKey(f,key,NULL,NULL,0,NULL,NULL);
    bool ok=wrote==1 && !fflush(f) && !fsync(fd);
    return !fclose(f) && ok;
}

/* Only exchange a private pair. Never recursively delete unrelated files. */
static int previous(const char *name)
{
    int fd=open(name,O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return -1;
    struct stat st;
    bool ok=!fstat(fd,&st) && st.st_uid==geteuid() && !(st.st_mode&0077);
    DIR *entries=fdopendir(dup(fd));
    if (!entries) { close(fd); return -1; }
    size_t count=0;
    struct dirent *entry;
    errno=0;
    while ((entry=readdir(entries)))
        if (strcmp(entry->d_name,".") && strcmp(entry->d_name,"..")) count++;
    ok=ok && !errno && count==3;
    closedir(entries);
    const char *files[]={"server.key","server.crt",".kahaf-managed"};
    for (int i=0;i<3;i++)
        ok=ok && !fstatat(fd,files[i],&st,AT_SYMLINK_NOFOLLOW) &&
            S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
            st.st_nlink==1 && !(st.st_mode&0077);
    if (!ok) { close(fd); return -1; }
    return fd;
}

static void empty(int dir)
{
    unlinkat(dir,".kahaf-managed",0);
    unlinkat(dir,"server.key",0);
    unlinkat(dir,"server.crt",0);
}

/* What a power cut left of an earlier attempt: a new pair that never became
 * the current one, or the old one after the exchange. */
static void sweep(int parent)
{
    DIR *entries=fdopendir(dup(parent));
    if (!entries) return;
    rewinddir(entries);
    for (struct dirent *e;(e=readdir(entries));) {
        if (strncmp(e->d_name,".tls.",5) || strlen(e->d_name)!=11) continue;
        int dir=openat(parent,e->d_name,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
        if (dir<0) continue;
        empty(dir);
        close(dir);
        unlinkat(parent,e->d_name,AT_REMOVEDIR);
    }
    closedir(entries);
}

/* Puts the pair on the disk and in the place of name in one step. */
static bool publish(int parent,const char *name,bool rotate,const Pair *new)
{
    int old=rotate ? previous(name) : -1;
    if (rotate && old<0) return false;
    sweep(parent);
    char stage[]=".tls.XXXXXX";
    bool created=mkdtemp(stage)!=NULL;
    int dir=created ? open(stage,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC) : -1;
    int marker=dir<0 ? -1 : openat(dir,".kahaf-managed",O_CREAT|O_EXCL|O_WRONLY,0600);
    bool ready=marker>=0 && !close(marker) &&
        save(dir,"server.key",new->key,NULL) && save(dir,"server.crt",NULL,new->cert) &&
        !fsync(dir);
    bool published=ready && !syscall(SYS_renameat2,parent,stage,parent,name,
                                     rotate ? RENAME_EXCHANGE : RENAME_NOREPLACE);
    bool ok=published && !fsync(parent);
    int cleanup=published ? old : dir;
    if (cleanup>=0 && (!published || ok)) empty(cleanup);
    if (dir>=0) close(dir);
    if (old>=0) close(old);
    if (created && (!published || rotate) && unlinkat(parent,stage,AT_REMOVEDIR)) ok=false;
    return ok && !fsync(parent);
}

static Pair fresh(void)
{
    return (Pair){EVP_PKEY_Q_keygen(NULL,NULL,"EC","prime256v1"),X509_new()};
}

static void drop(Pair *p)
{
    EVP_PKEY_free(p->key);
    X509_free(p->cert);
    *p=(Pair){0};
}

static FILE *reads(int dir,const char *name)
{
    struct stat st;
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    FILE *f=fd<0 || fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_uid!=geteuid() || (st.st_mode&0077) ? NULL : fdopen(fd,"r");
    if (!f && fd>=0) close(fd);
    return f;
}

/* The owner's authority, and only if it may vouch for this certificate until
 * its end. A browser shows a wrong one as an error that nobody can pass, a
 * certificate that signs itself only as a warning. */
static bool authority(const char *path,Pair *by)
{
    int dir=open(path,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (dir<0) return false;
    FILE *key=reads(dir,"server.key"),*cert=reads(dir,"server.crt");
    if (key) by->key=PEM_read_PrivateKey(key,NULL,NULL,NULL);
    if (cert) by->cert=PEM_read_X509(cert,NULL,NULL,NULL);
    if (key) fclose(key);
    if (cert) fclose(cert);
    close(dir);
    return by->key && by->cert && X509_check_private_key(by->cert,by->key)==1 && X509_check_ca(by->cert)==1;
}

static bool covered(X509 *cert,const Pair *by)
{
    /* The check reads names that the library collects once. Those of a
     * certificate that was just built can be missing, those of a copy are not. */
    X509 *copy=X509_dup(cert);
    NAME_CONSTRAINTS *limit=X509_get_ext_d2i(by->cert,NID_name_constraints,NULL,NULL);
    bool ok=copy && X509_check_purpose(copy,-1,0)==1 && limit && NAME_CONSTRAINTS_check(copy,limit)==X509_V_OK &&
        ASN1_TIME_compare(X509_get0_notAfter(cert),X509_get0_notAfter(by->cert))<=0 &&
        ASN1_TIME_compare(X509_get0_notBefore(cert),X509_get0_notBefore(by->cert))>=0;
    NAME_CONSTRAINTS_free(limit);
    X509_free(copy);
    return ok;
}

bool tls_identity(int parent,const char *ip,bool rotate,const char *signer)
{
    if (!geteuid() || !getegid() || !private_ip(ip)) return false;
    Pair new=fresh(),by={0};
    bool ok=new.key && new.cert;
    bool vouched=ok && signer && authority(signer,&by) && issue(new.cert,new.key,ip,&by) && covered(new.cert,&by);
    if (ok && !vouched) {
        X509_free(new.cert);
        new.cert=X509_new();
        ok=new.cert && issue(new.cert,new.key,ip,NULL);
    }
    ok=ok && publish(parent,"tls",rotate,&new);
    drop(&by);
    drop(&new);
    return ok;
}

bool tls_authority(int parent,const char *const ips[],int count,bool rotate)
{
    if (!geteuid() || !getegid() || count<1 || count>2) return false;
    Pair new=fresh();
    bool ok=new.key && new.cert && vouch(new.cert,new.key,ips,count) && publish(parent,"ca",rotate,&new);
    drop(&new);
    return ok;
}

/* It is gone in one step. The devices keep their copy until the owner deletes
 * it there, which harms nobody: the key does not exist any more. */
bool tls_authority_end(int parent)
{
    char stage[]=".tls.XXXXXX";
    int old=geteuid() ? previous("ca") : -1;
    if (old<0) return false;
    sweep(parent); /* Also no key that a power cut left behind. */
    bool made=mkdtemp(stage)!=NULL,ok=made && !renameat(parent,"ca",parent,stage) && !fsync(parent);
    if (ok) empty(old);
    close(old);
    if (made && unlinkat(parent,stage,AT_REMOVEDIR)) ok=false;
    return ok && !fsync(parent);
}
