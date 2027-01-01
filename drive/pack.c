#define _GNU_SOURCE
#include "drive.h"
#include "../control/tool.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#ifndef KAHAF_VERSION
#error "The version of the package is part of every file"
#endif
#ifndef SYSUPGRADE
#define SYSUPGRADE "/sbin/sysupgrade"
#endif
#ifndef TAR
#define TAR "/bin/tar"
#endif
#ifndef RM
#define RM "/bin/rm"
#endif
#ifndef BOARD_FILE
#define BOARD_FILE "/tmp/sysinfo/board_name"
#endif
#define HOME ROOT "/etc/kahaf"
#define STATE HOME "/state"
#define BEFORE_DIR ROOT "/etc/kahaf-before"
#define STAGE WORK_DIR "/stage"
#define SERVICES ROOT "/etc/init.d/"
#define LATER "/etc/uci-defaults/10_kahaf_services"
enum { MINUTES=180 };

static const unsigned char magic[8]={'K','A','H','A','F','O','S',1};

static void put64(unsigned char *p,uint64_t v) { for (int i=7;i>=0;i--,v>>=8) p[i]=(unsigned char)v; }
static uint64_t get64(const unsigned char *p)
{
    uint64_t v=0;
    for (int i=0;i<8;i++) v=v<<8|p[i];
    return v;
}

static bool read_all(int fd,void *to,size_t n)
{
    for (unsigned char *p=to;n;) {
        ssize_t got=read(fd,p,n);
        if (got<0 && errno==EINTR) continue;
        if (got<=0) return false;
        p+=got;
        n-=(size_t)got;
    }
    return true;
}

static bool write_all(int fd,const void *from,size_t n)
{
    for (const unsigned char *p=from;n;) {
        ssize_t put=write(fd,p,n);
        if (put<0 && errno==EINTR) continue;
        if (put<=0) return false;
        p+=put;
        n-=(size_t)put;
    }
    return true;
}

static int create(const char *path)
{
    return open(path,O_RDWR|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
}

static int look(const char *path)
{
    return open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
}

static bool there(const char *path)
{
    struct stat st;
    return !lstat(path,&st);
}

static void wipe(const char *path)
{
    char *const args[]={RM,"-rf",(char *)path,NULL};
    if (there(path)) run(args,NULL,NULL,0);
}

static bool line_of(const char *path,char *out,size_t size)
{
    int fd=look(path);
    ssize_t n=fd<0 ? -1 : read(fd,out,size-1);
    if (fd>=0) close(fd);
    out[n>0 ? n : 0]=0;
    out[strcspn(out,"\r\n")]=0;
    return *out;
}

/* Atomic and on the disk. */
bool write_file(const char *path,const void *data,size_t size)
{
    char fresh[300];
    if (snprintf(fresh,sizeof fresh,"%s.new",path)>=(int)sizeof fresh) return false;
    int fd=create(fresh);
    bool ok=fd>=0 && write_all(fd,data,size) && !fsync(fd);
    if (fd>=0) ok=!close(fd) && ok;
    if (ok && !rename(fresh,path)) return true;
    unlink(fresh);
    return false;
}

/* ---- The seal ---- */

/* Characters, not bytes, so the minimum also holds for Bengali. */
bool seal_passphrase(const char *pass)
{
    size_t size=strlen(pass),characters=0;
    for (size_t i=0;i<size;i++) characters+=((unsigned char)pass[i]&0xc0)!=0x80;
    return size<=PASS_MAX && characters>=PASS_MIN;
}

bool seal_derive(Seal *s,const char *pass,bool fresh)
{
    return (!fresh || RAND_bytes(s->salt,sizeof s->salt)==1) &&
        EVP_PBE_scrypt(pass,strlen(pass),s->salt,sizeof s->salt,32768,8,3,UINT64_C(48)*1024*1024,s->master,sizeof s->master)==1;
}

static bool crypt_part(const unsigned char key[32],const unsigned char *head,uint64_t number,bool seal,
                       const unsigned char *in,size_t n,unsigned char *out)
{
    unsigned char nonce[12]={0},tag[SEAL_TAG];
    int used=0,tail=0;
    put64(nonce+4,number);
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();
    if (!seal) memcpy(tag,in+n,sizeof tag);
    bool ok=c && EVP_CipherInit_ex(c,EVP_aes_256_gcm(),NULL,key,nonce,seal)==1 &&
        EVP_CipherUpdate(c,NULL,&used,head,SEAL_HEAD)==1 &&
        EVP_CipherUpdate(c,out,&used,in,(int)n)==1 && used==(int)n &&
        (seal || EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,SEAL_TAG,tag)==1) &&
        EVP_CipherFinal_ex(c,out+used,&tail)==1 && !tail &&
        (!seal || EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,SEAL_TAG,out+n)==1);
    EVP_CIPHER_CTX_free(c);
    return ok;
}

/* Every part of one file, in either direction. FINE, WRONG_PASS if the first
 * part does not open, DAMAGED if a later one does not, or FAILED. */
static enum Trouble crypt_file(const Seal *s,const unsigned char *head,uint64_t size,bool seal,int in,int out)
{
    unsigned char key[32],*a=malloc(SEAL_PART+SEAL_TAG),*b=malloc(SEAL_PART+SEAL_TAG);
    unsigned length=0;
    enum Trouble rc=a && b && HMAC(EVP_sha256(),s->master,sizeof s->master,head,SEAL_HEAD,key,&length) && length==sizeof key ? FINE : FAILED;
    for (uint64_t part=0;!rc && size;part++) {
        size_t n=size<SEAL_PART ? (size_t)size : SEAL_PART;
        if (!read_all(in,a,seal ? n : n+SEAL_TAG)) rc=seal ? FAILED : DAMAGED;
        else if (!crypt_part(key,head,part,seal,a,n,b)) rc=seal ? FAILED : part ? DAMAGED : WRONG_PASS;
        else if (!write_all(out,b,seal ? n+SEAL_TAG : n)) rc=NO_SPACE;
        size-=n;
    }
    OPENSSL_cleanse(key,sizeof key);
    if (a) OPENSSL_cleanse(a,SEAL_PART);
    if (b) OPENSSL_cleanse(b,SEAL_PART);
    free(a);
    free(b);
    return rc;
}

/* ---- Collecting ---- */

/* No links among the live records, where another account may write. Our own
 * folder needs none of that, and SQLite would refuse it: /var is a link there. */
static int links(const char *path) { return strncmp(path,RUN_DIR "/",strlen(RUN_DIR)+1) ? SQLITE_OPEN_NOFOLLOW : 0; }

/* One consistent copy, while the programs go on writing, checked afterwards. */
static bool snapshot(const char *from,const char *to)
{
    sqlite3 *a=NULL,*b=NULL;
    sqlite3_stmt *q=NULL;
    bool ok=!sqlite3_open_v2(from,&a,SQLITE_OPEN_READONLY|links(from),NULL) && !sqlite3_busy_timeout(a,5000) &&
        !sqlite3_open_v2(to,&b,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|links(to),NULL);
    if (ok) {
        sqlite3_backup *copy=sqlite3_backup_init(b,"main",a,"main");
        int rc=SQLITE_ERROR;
        for (int i=0;copy && i<50;i++) {
            rc=sqlite3_backup_step(copy,-1);
            if (rc!=SQLITE_BUSY && rc!=SQLITE_LOCKED) break;
            sqlite3_sleep(100);
        }
        ok=copy && !sqlite3_backup_finish(copy) && rc==SQLITE_DONE;
    }
    ok=ok && !sqlite3_prepare_v2(b,"PRAGMA quick_check(1)",-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW &&
        !strcmp((const char *)sqlite3_column_text(q,0),"ok");
    sqlite3_finalize(q);
    sqlite3_close(a);
    return !sqlite3_close(b) && ok;
}

static int64_t customers_in(const char *path)
{
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    int64_t n=-1;
    if (there(path) && !sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY|links(path),NULL) && !sqlite3_busy_timeout(db,3000) &&
        !sqlite3_prepare_v2(db,"SELECT count(*) FROM customer WHERE retired=0",-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW) n=sqlite3_column_int64(q,0);
    sqlite3_finalize(q);
    sqlite3_close(db);
    return n;
}

int64_t count_customers(void) { return customers_in(STATE "/billing.db"); }

static bool copy_file(const char *from,const char *to,int64_t *bytes)
{
    unsigned char part[8192];
    struct stat st;
    int a=look(from),b=a<0 ? -1 : create(to);
    bool ok=b>=0 && !fstat(a,&st) && S_ISREG(st.st_mode) && !fchown(b,st.st_uid,st.st_gid);
    ssize_t n=0;
    while (ok && (n=read(a,part,sizeof part))>0) {
        ok=write_all(b,part,(size_t)n);
        *bytes+=n;
    }
    OPENSSL_cleanse(part,sizeof part);
    if (a>=0) close(a);
    if (b>=0) ok=!close(b) && ok;
    return ok && !n;
}

static bool ends(const char *name,const char *end)
{
    size_t a=strlen(name),b=strlen(end);
    return a>b && !strcmp(name+a-b,end);
}

/* The files of the record folder. Its databases as snapshots, and without the
 * older copies in the folders there: they would only make every file larger. */
static bool records(int64_t *bytes)
{
    DIR *dir=opendir(STATE);
    if (!dir) return errno==ENOENT;
    bool ok=true;
    for (struct dirent *e;ok && (e=readdir(dir));) {
        char from[600],to[600];
        struct stat st;
        snprintf(from,sizeof from,STATE "/%s",e->d_name);
        snprintf(to,sizeof to,STAGE "/etc/kahaf/state/%s",e->d_name);
        if (lstat(from,&st)) { ok=errno==ENOENT; continue; }
        if (!S_ISREG(st.st_mode) || ends(e->d_name,".new") || ends(e->d_name,"-journal") || ends(e->d_name,"-new.db")) continue;
        if (!ends(e->d_name,".db")) { ok=copy_file(from,to,bytes); continue; }
        ok=snapshot(from,to) && !chown(to,st.st_uid,st.st_gid) && !chmod(to,0600);
        *bytes+=st.st_size;
    }
    closedir(dir);
    return ok;
}

static bool plain(const char *s,const char *more)
{
    if (!*s) return false;
    for (;*s;s++) if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-",*s) && !strchr(more,*s)) return false;
    return true;
}

/* Which services start by themselves, as sysupgrade keeps it. OpenWrt runs this
 * once at the next start and deletes it. */
static bool services(void)
{
    glob_t found;
    FILE *f=fopen(STAGE LATER,"we");
    bool ok=f && !glob(SERVICES "*",0,NULL,&found);
    for (size_t i=0;ok && i<found.gl_pathc;i++) {
        const char *name=strrchr(found.gl_pathv[i],'/')+1;
        char pattern[400];
        glob_t on;
        if (!plain(name,"") || strlen(name)>64) continue;
        snprintf(pattern,sizeof pattern,ROOT "/etc/rc.d/S[0-9][0-9]%s",name);
        bool enabled=!glob(pattern,0,NULL,&on);
        if (enabled) globfree(&on);
        fprintf(f,"[ ! -x /etc/init.d/%s ] || /etc/init.d/%s %s\n",name,name,enabled ? "enable" : "disable");
    }
    if (ok) globfree(&found);
    if (f) {
        fputs("exit 0\n",f);
        ok=!ferror(f) && ok;
        ok=!fclose(f) && ok;
    }
    return ok;
}

/* What an upgrade with "Keep settings" would keep, by the router's own list. */
static bool settings(int64_t *bytes)
{
    enum { MOST=128*1024 };
    char *text=malloc(MOST),*save;
    char *const args[]={SYSUPGRADE,"-l",NULL};
    FILE *f=fopen(WORK_DIR "/list","we");
    bool ok=text && f && run_for(args,NULL,text,MOST,60) && strlen(text)<MOST-1;
    int count=0;
    for (char *one=ok ? strtok_r(text,"\n",&save) : NULL;one;one=strtok_r(NULL,"\n",&save)) {
        char path[600];
        struct stat st;
        if (*one!='/' || !strncmp(one,"/etc/kahaf/state/",17) || !strncmp(one,"/etc/kahaf-before/",18)) continue;
        if (snprintf(path,sizeof path,ROOT "%s",one)>=(int)sizeof path || lstat(path,&st)) continue;
        *bytes+=st.st_size;
        fprintf(f,"%s\n",one+1);
        count++;
    }
    if (f) ok=!fclose(f) && ok;
    free(text);
    return ok && count;
}

static bool folders(void)
{
    static const char *const all[]={"","/etc","/etc/uci-defaults","/etc/kahaf","/etc/kahaf/state"};
    bool ok=true;
    for (size_t i=0;ok && i<sizeof all/sizeof *all;i++) {
        char path[300];
        snprintf(path,sizeof path,STAGE "%s",all[i]);
        ok=!mkdir(path,i>2 ? 0700 : 0755);
    }
    return ok;
}

static bool append(int out,const char *path)
{
    unsigned char part[8192],size[8];
    struct stat st;
    int in=look(path);
    bool ok=in>=0 && !fstat(in,&st) && st.st_size>0;
    if (ok) put64(size,(uint64_t)st.st_size);
    ok=ok && write_all(out,size,sizeof size);
    ssize_t n=0;
    while (ok && (n=read(in,part,sizeof part))>0) ok=write_all(out,part,(size_t)n);
    if (in>=0) close(in);
    return ok && !n;
}

static void about(Info *i)
{
    char text[2048]={0},*at;
    memset(i,0,sizeof *i);
    snprintf(i->version,sizeof i->version,"%s",KAHAF_VERSION);
    line_of(BOARD_FILE,i->board,sizeof i->board);
    int fd=look(ROOT "/etc/openwrt_release");
    if (fd>=0) {
        if (read(fd,text,sizeof text-1)<0) text[0]=0;
        close(fd);
    }
    if ((at=strstr(text,"DISTRIB_RELEASE='"))) {
        at+=17;
        snprintf(i->release,sizeof i->release,"%.*s",(int)strcspn(at,"'\n"),at);
    }
}

static bool room(const char *path,uint64_t bytes)
{
    struct statvfs fs;
    return !statvfs(path,&fs) && (uint64_t)fs.f_bavail*fs.f_frsize>bytes+1024*1024;
}

/* Names the step in the system log, which the owner can send. */
static bool step(const char *name,bool ok)
{
    if (!ok) fprintf(stderr,"Copy of everything: %s failed\n",name);
    return ok;
}

static enum Trouble collect(const Seal *seal,int64_t made)
{
    Info i;
    int64_t bytes=0;
    unsigned char head[SEAL_HEAD]={0};
    char text[INFO_SIZE]={0};
    about(&i);
    if (!step("router model",plain(i.board,",") && plain(i.release,""))) return NO_COPY;
    if (!step("list of settings",settings(&bytes))) return NO_COPY;
    struct stat st;
    if (!lstat(STATE "/usage.db",&st)) bytes+=st.st_size;
    /* Files, archives, content and sealed file are in memory for a moment. */
    if (!room(RUN_DIR,(uint64_t)bytes*4)) return NO_SPACE;
    if (!step("work folder",folders()) || !step("records",records(&bytes)) || !step("services",services())) return NO_COPY;
    char *const first[]={TAR,"-czf",WORK_DIR "/files.tgz","-C",ROOT "/","-T",WORK_DIR "/list",NULL};
    /* Without the folders above, whose rights would come along to the router. */
    char *const second[]={TAR,"-czf",WORK_DIR "/state.tgz","-C",STAGE,"etc/kahaf","." LATER,NULL};
    if (!step("settings",run_for(first,NULL,NULL,0,MINUTES)) || !step("archive",run_for(second,NULL,NULL,0,MINUTES))) return NO_COPY;
    i.customers=customers_in(STAGE "/etc/kahaf/state/billing.db");
    wipe(STAGE);
    snprintf(text,sizeof text,"v=1\nmade=%lld\nversion=%s\nrelease=%s\nboard=%s\ncustomers=%lld\nbytes=%lld\n",
             (long long)made,i.version,i.release,i.board,(long long)i.customers,(long long)bytes);
    int in=create(WORK_DIR "/content"),out=create(SEALED);
    enum Trouble rc=in>=0 && out>=0 && write_all(in,text,sizeof text) && append(in,WORK_DIR "/files.tgz") && append(in,WORK_DIR "/state.tgz") ? FINE : NO_SPACE;
    off_t size=rc ? 0 : lseek(in,0,SEEK_CUR);
    if (!rc && size>SEAL_LIMIT) rc=TOO_LARGE;
    memcpy(head,magic,sizeof magic);
    put64(head+8,(uint64_t)made);
    memcpy(head+16,seal->salt,16);
    put64(head+48,(uint64_t)size);
    if (!rc && (RAND_bytes(head+32,16)!=1 || lseek(in,0,SEEK_SET))) rc=FAILED;
    if (!rc && !write_all(out,head,sizeof head)) rc=NO_SPACE;
    if (!rc) rc=crypt_file(seal,head,(uint64_t)size,true,in,out);
    if (in>=0) close(in);
    if (out>=0 && close(out) && !rc) rc=NO_SPACE;
    return rc;
}

enum Trouble pack(const Seal *seal,int64_t made)
{
    wipe(WORK_DIR);
    enum Trouble rc=mkdir(WORK_DIR,0700) ? FAILED : collect(seal,made);
    /* Nothing that can be read stays, whatever happened. */
    wipe(STAGE);
    static const char *const open[]={"/files.tgz","/state.tgz","/content","/list"};
    for (size_t i=0;i<sizeof open/sizeof *open;i++) {
        char path[300];
        snprintf(path,sizeof path,WORK_DIR "%s",open[i]);
        unlink(path);
    }
    if (rc) wipe(WORK_DIR);
    return rc;
}

/* ---- The way back ---- */

static bool value(const char *text,const char *key,char *out,size_t size)
{
    char name[32];
    snprintf(name,sizeof name,"\n%s=",key);
    const char *at=strstr(text,name);
    if (!at) return false;
    at+=strlen(name);
    size_t n=strcspn(at,"\n");
    if (!n || n>=size) return false;
    memcpy(out,at,n);
    out[n]=0;
    return true;
}

static bool whole(const char *text,const char *key,int64_t *out)
{
    char word[24],*end;
    if (!value(text,key,word,sizeof word)) return false;
    *out=strtoll(word,&end,10);
    return !*end;
}

static bool read_info(const char *text,Info *i)
{
    return !strncmp(text,"v=1\n",4) && whole(text,"made",&i->made) && whole(text,"customers",&i->customers) && whole(text,"bytes",&i->bytes) &&
        i->bytes>=0 && value(text,"version",i->version,sizeof i->version) && plain(i->version,"") && value(text,"release",i->release,sizeof i->release) &&
        plain(i->release,"") && value(text,"board",i->board,sizeof i->board) && plain(i->board,",");
}

/* Is a newer than b? Numbers with dots. Another form is never newer or older. */
static bool newer(const char *a,const char *b)
{
    int x[3]={0},y[3]={0};
    if (sscanf(a,"%d.%d.%d",x,x+1,x+2)<2 || sscanf(b,"%d.%d.%d",y,y+1,y+2)<2) return strcmp(a,b)!=0;
    for (int i=0;i<3;i++) if (x[i]!=y[i]) return x[i]>y[i];
    return false;
}

static bool split(int in,const char *path,uint64_t *left)
{
    unsigned char part[8192],size[8];
    if (*left<8 || !read_all(in,size,8)) return false;
    uint64_t n=get64(size);
    *left-=8;
    int out=create(path);
    bool ok=out>=0 && n && n<=*left;
    if (ok) *left-=n;
    while (ok && n) {
        size_t one=n<sizeof part ? (size_t)n : sizeof part;
        ok=read_all(in,part,one) && write_all(out,part,one);
        n-=one;
    }
    OPENSSL_cleanse(part,sizeof part);
    if (out>=0) ok=!close(out) && ok;
    return ok;
}

static enum Trouble open_file(const char *file,const char *pass,Info *info)
{
    unsigned char head[SEAL_HEAD];
    char text[INFO_SIZE+1]={0};
    struct stat st;
    Seal s;
    Info here;
    int in=look(file),out=-1;
    enum Trouble rc=NO_FILE;
    uint64_t size=0;
    if (in>=0 && !fstat(in,&st) && S_ISREG(st.st_mode) && read_all(in,head,sizeof head) && !memcmp(head,magic,sizeof magic)) {
        size=get64(head+48);
        uint64_t parts=(size+SEAL_PART-1)/SEAL_PART;
        rc=size<=INFO_SIZE || size>SEAL_LIMIT || (uint64_t)st.st_size!=SEAL_HEAD+size+parts*SEAL_TAG ? DAMAGED : FINE;
    }
    if (!rc && !room(RUN_DIR,size*8)) rc=NO_SPACE;
    if (!rc) {
        memcpy(s.salt,head+16,16);
        out=create(STAGED_DIR "/content");
        rc=out<0 || !seal_derive(&s,pass,false) ? FAILED : crypt_file(&s,head,size,false,in,out);
        OPENSSL_cleanse(&s,sizeof s);
    }
    if (in>=0) close(in);
    if (!rc) {
        uint64_t left=size-INFO_SIZE;
        rc=!lseek(out,0,SEEK_SET) && read_all(out,text,INFO_SIZE) && read_info(text,info) && split(out,STAGED_DIR "/files.tgz",&left) &&
            split(out,STAGED_DIR "/state.tgz",&left) && !left ? FINE : DAMAGED;
    }
    if (out>=0) close(out);
    unlink(STAGED_DIR "/content");
    if (rc) return rc;
    about(&here);
    if (strcmp(info->board,here.board)) return WRONG_ROUTER;
    if (newer(info->version,here.version) || newer(info->release,here.release)) return NEWER;
    if (!room(ROOT "/etc",(uint64_t)info->bytes)) return NO_SPACE;
    /* Both archives to their end, and the records as they will be used. */
    char *const list[]={TAR,"-tzf",STAGED_DIR "/files.tgz",NULL};
    char *const look_in[]={TAR,"-xzf",STAGED_DIR "/state.tgz","-C",STAGED_DIR "/check",NULL};
    bool ok=!mkdir(STAGED_DIR "/check",0700) && run_for(list,NULL,NULL,0,MINUTES) && run_for(look_in,NULL,NULL,0,MINUTES);
    if (ok && there(STAGED_DIR "/check/etc/kahaf/state/billing.db"))
        ok=snapshot(STAGED_DIR "/check/etc/kahaf/state/billing.db",STAGED_DIR "/check/again.db") && customers_in(STAGED_DIR "/check/again.db")==info->customers;
    wipe(STAGED_DIR "/check");
    return ok && write_file(STAGED_DIR "/info",text,INFO_SIZE) ? FINE : DAMAGED;
}

enum Trouble unpack(const char *file,const char *pass,Info *info)
{
    unstage();
    enum Trouble rc=mkdir(STAGED_DIR,0700) ? FAILED : open_file(file,pass,info);
    if (rc) unstage();
    return rc;
}

bool staged(Info *info)
{
    char text[INFO_SIZE+1]={0};
    int fd=look(STAGED_DIR "/info");
    bool ok=fd>=0 && read_all(fd,text,INFO_SIZE) && read_info(text,info);
    if (fd>=0) close(fd);
    return ok;
}

void unstage(void) { wipe(STAGED_DIR); }

static void each_service(const char *action)
{
    static const char *const all[]={"kahaf-drive","kahaf-bot","kahaf-renewal","kahaf-luci","kahaf-https","kahaf-portal","kahaf-traffic",
        "kahaf-policy","kahaf-ports","kahaf-addresses","kahaf-control","kahaf"};
    const int count=sizeof all/sizeof *all;
    bool up=!strcmp(action,"start");
    for (int i=0;i<count;i++) {
        char path[300];
        snprintf(path,sizeof path,SERVICES "%s",all[up ? count-1-i : i]);
        char *const args[]={path,(char *)action,NULL};
        if (!access(path,X_OK)) run(args,NULL,NULL,0);
    }
}

/* Of the files that come: "list" gets those that are here already, which are
 * kept, and "new" the others, which go again if the restore fails. */
static bool sort_out(void)
{
    enum { MOST=128*1024 };
    char *text=malloc(MOST),*save;
    char *const args[]={TAR,"-tzf",STAGED_DIR "/files.tgz",NULL};
    FILE *old=fopen(BEFORE_DIR "/list","we"),*fresh=fopen(BEFORE_DIR "/new","we");
    bool ok=text && old && fresh && run_for(args,NULL,text,MOST,MINUTES) && strlen(text)<MOST-1;
    int count=0;
    for (char *one=ok ? strtok_r(text,"\n",&save) : NULL;one && ok;one=strtok_r(NULL,"\n",&save)) {
        char path[600];
        ok=*one!='/' && !strstr(one,"..") && snprintf(path,sizeof path,ROOT "/%s",one)<(int)sizeof path;
        if (!ok || ends(one,"/") || !strncmp(one,"etc/kahaf/",10)) continue;
        bool here=there(path);
        count+=here;
        fprintf(here ? old : fresh,"%s\n",one);
    }
    if (old) ok=!fclose(old) && ok;
    if (fresh) ok=!fclose(fresh) && ok;
    free(text);
    return ok && count;
}

static void forget(void)
{
    char one[500],path[600];
    FILE *f=fopen(BEFORE_DIR "/new","re");
    while (f && fgets(one,sizeof one,f)) {
        one[strcspn(one,"\n")]=0;
        snprintf(path,sizeof path,ROOT "/%s",one);
        unlink(path);
    }
    if (f) fclose(f);
}

enum Trouble apply(void)
{
    Info info;
    if (!staged(&info)) return NO_FILE;
    bool had=there(HOME);
    /* A folder that is missing here is made for all, as sysupgrade does it. */
    umask(0022);
    each_service("stop");
    wipe(BEFORE_DIR);
    char *const keep[]={TAR,"-czf",BEFORE_DIR "/settings.tgz","-C",ROOT "/","-T",BEFORE_DIR "/list",NULL};
    bool safe=!mkdir(BEFORE_DIR,0700) && sort_out() && run_for(keep,NULL,NULL,0,MINUTES) && (!had || !rename(HOME,BEFORE_DIR "/kahaf"));
    char *const first[]={TAR,"-xzf",STAGED_DIR "/files.tgz","-C",ROOT "/",NULL};
    char *const second[]={TAR,"-xzf",STAGED_DIR "/state.tgz","-C",ROOT "/",NULL};
    /* Private folders first: an archive of files makes missing ones for all. */
    bool ok=safe && !mkdir(HOME,0700) && !mkdir(HOME "/state",0700) && (!mkdir(KEEP_DIR,0700) || errno==EEXIST) &&
        run_for(first,NULL,NULL,0,MINUTES) && run_for(second,NULL,NULL,0,MINUTES) && count_customers()==info.customers;
    if (!ok) {
        if (safe) {
            char *const back[]={TAR,"-xzf",BEFORE_DIR "/settings.tgz","-C",ROOT "/",NULL};
            wipe(HOME);
            if (had && rename(BEFORE_DIR "/kahaf",HOME)) return FAILED;
            unlink(ROOT LATER);
            forget();
            run_for(back,NULL,NULL,0,MINUTES);
        }
        each_service("start");
    }
    unstage();
    sync();
    return ok ? FINE : FAILED;
}
