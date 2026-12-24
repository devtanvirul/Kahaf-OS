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
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* A certificate without an end does not exist. Apple's limit for one that no
 * public authority signed is 825 days, Chrome has none. See openwrt/HTTPS.md. */
#ifndef VALID_DAYS
#define VALID_DAYS 820L
#endif

static bool extension(X509 *cert,int nid,const char *value)
{
    X509_EXTENSION *ext=X509V3_EXT_conf_nid(NULL,NULL,nid,value);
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

static bool issue(X509 *cert,EVP_PKEY *key,const char *ip)
{
    char san[INET6_ADDRSTRLEN+4];
    if (strlen(ip)>=INET6_ADDRSTRLEN || !private_ip(ip)) return false;
    snprintf(san,sizeof san,"IP:%s",ip);
    unsigned char serial[16];
    if (RAND_bytes(serial,sizeof serial)!=1) return false;
    serial[0]=(serial[0]&0x7f)|0x01;
    BIGNUM *bn=BN_bin2bn(serial,sizeof serial,NULL);
    bool ok=bn && BN_to_ASN1_INTEGER(bn,X509_get_serialNumber(cert));
    BN_free(bn);
    X509_NAME *name=X509_get_subject_name(cert);
    return ok && name && X509_set_version(cert,2)==1 &&
        X509_NAME_add_entry_by_txt(name,"CN",MBSTRING_ASC,
            (const unsigned char *)"Kahaf private administration",-1,-1,0)==1 &&
        X509_set_issuer_name(cert,name)==1 && X509_set_pubkey(cert,key)==1 &&
        X509_gmtime_adj(X509_getm_notBefore(cert),-300) &&
        X509_gmtime_adj(X509_getm_notAfter(cert),VALID_DAYS*86400) &&
        extension(cert,NID_basic_constraints,"critical,CA:FALSE") &&
        extension(cert,NID_key_usage,"critical,digitalSignature") &&
        extension(cert,NID_ext_key_usage,"serverAuth") &&
        extension(cert,NID_subject_alt_name,san) &&
        X509_sign(cert,key,EVP_sha256())>0 && X509_verify(cert,key)==1 &&
        X509_check_ip_asc(cert,ip,0)==1;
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
static int previous(void)
{
    int fd=open("tls",O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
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

bool tls_identity(int parent,const char *ip,bool rotate)
{
    if (!geteuid() || !getegid() || !private_ip(ip)) return false;
    int old=rotate ? previous() : -1;
    if (rotate && old<0) return false;
    sweep(parent);
    char stage[]=".tls.XXXXXX";
    bool created=mkdtemp(stage)!=NULL;
    int dir=created ? open(stage,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC) : -1;
    EVP_PKEY *key=EVP_PKEY_Q_keygen(NULL,NULL,"EC","prime256v1");
    X509 *cert=X509_new();
    int marker=dir<0 ? -1 : openat(dir,".kahaf-managed",O_CREAT|O_EXCL|O_WRONLY,0600);
    bool ready=marker>=0 && !close(marker) && key && cert && issue(cert,key,ip) &&
        save(dir,"server.key",key,NULL) && save(dir,"server.crt",NULL,cert) &&
        !fsync(dir);
    EVP_PKEY_free(key);
    X509_free(cert);
    bool published=ready && !syscall(SYS_renameat2,parent,stage,parent,"tls",
                                     rotate ? RENAME_EXCHANGE : RENAME_NOREPLACE);
    bool ok=published && !fsync(parent);
    int cleanup=published ? old : dir;
    if (cleanup>=0 && (!published || ok)) empty(cleanup);
    if (dir>=0) close(dir);
    if (old>=0) close(old);
    if (created && (!published || rotate) && unlinkat(parent,stage,AT_REMOVEDIR)) ok=false;
    return ok && !fsync(parent);
}
