/* The whole setup of the router, sealed, twice a day into the owner's Google
 * Drive, and back onto a router that was reset. rpcd runs this as root for a
 * signed-in LuCI user with the kahaf access group, and the service kahaf-drive
 * keeps one running. Collecting needs root. The part that speaks to the internet
 * runs as the user kahaf and holds nothing but the sealed file. */
#define _GNU_SOURCE
#include "drive.h"
#include "../bot/json.h"
#include "../control/tool.h"
#include "../policy/clock_rule.h"
#include "../policy/drive_state.h"
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef ACCOUNT
#define ACCOUNT "kahaf"
#endif
#ifndef REBOOT
#define REBOOT "/sbin/reboot"
#endif
#ifndef SERVICE
#define SERVICE "/etc/init.d/kahaf-drive"
#endif
#ifndef TICK
#define TICK 5
#endif
#ifndef REST_SOON
#define REST_SOON 30
#endif
#ifndef REST_FIRST
#define REST_FIRST 300
#endif
#define UPLOAD RUN_DIR "/upload"
#define CONFIG KEEP_DIR "/config"
#define KEY KEEP_DIR "/key"
#define LAST KEEP_DIR "/last"
#define NOW RUN_DIR "/now"
#define LOCK RUN_DIR "/lock"
#define BROKEN RUN_DIR "/broken"
/* 03:10 and 15:10 in Dhaka, which are 21:10 and 09:10 UTC. */
enum { HALF=43200, OFFSET=33000, REST_MOST=3600, SEND_MOST=900, STAGED_MOST=1800 };

static const char *const names[TROUBLES]={"","clock","space","copy","net","trust","signin","script","key","answer","many","large",
    "file","pass","damaged","router","newer","busy","failed"};

typedef struct { char magic[8],url[URL_MOST],key[KEY_SIZE+8]; Seal seal; } Config;
static const char mark[8]="KDRIVE1";

static bool load(Config *c)
{
    struct stat st;
    int fd=open(CONFIG,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    bool ok=fd>=0 && !fstat(fd,&st) && st.st_uid==geteuid() && !(st.st_mode&0077) && read(fd,c,sizeof *c)==sizeof *c &&
        !memcmp(c->magic,mark,sizeof mark) && !c->url[URL_MOST-1] && !c->key[KEY_SIZE] && url_valid(c->url);
    if (fd>=0) close(fd);
    if (!ok) OPENSSL_cleanse(c,sizeof *c);
    return ok;
}

static int fail(enum Trouble why)
{
    printf("{\"error\":\"%s\"}\n",names[why]);
    return 0;
}

static bool folders(void)
{
    struct stat st;
    mkdir(RUN_DIR,0755);
    chmod(RUN_DIR,0755);
    mkdir(KEEP_DIR,0700);
    return !lstat(RUN_DIR,&st) && S_ISDIR(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0022) &&
        !lstat(KEEP_DIR,&st) && S_ISDIR(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0022) && !chmod(KEEP_DIR,0700);
}

/* One at a time: a copy, a look into a file, or a restore. */
static int lock(void)
{
    int fd=open(LOCK,O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd>=0 && !flock(fd,LOCK_EX|LOCK_NB)) return fd;
    if (fd>=0) close(fd);
    return -1;
}

static void last(DriveState *s)
{
    char text[64]={0};
    long long when,size;
    int fd=open(LAST,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (fd<0) return;
    if (read(fd,text,sizeof text-1)>0 && sscanf(text,"%lld %lld",&when,&size)==2) {
        s->last=when;
        s->size=size;
    }
    close(fd);
}

static void tell(const DriveState *s)
{
    char text[160];
    int n=snprintf(text,sizeof text,"%d %d %d %lld %lld %lld\n",s->on,s->busy,s->trouble,(long long)s->tried,(long long)s->last,(long long)s->size);
    if (write_file(DRIVE_STATE_FILE,text,(size_t)n)) chmod(DRIVE_STATE_FILE,0644);
}

static void clear_work(void)
{
    char *const args[]={"/bin/rm","-rf",WORK_DIR,NULL};
    run(args,NULL,NULL,0);
}

/* The name of a program in the process list, for the one that must not meet us. */
static bool flashing(void)
{
    char *const args[]={"/bin/pidof","sysupgrade",NULL};
    return run(args,NULL,NULL,0);
}

static enum Trouble send_sealed(Config *c,int64_t made)
{
    const struct passwd *pw=getpwnam(ACCOUNT);
    if (!pw || !pw->pw_uid || !pw->pw_gid) return FAILED;
    /* The only thing that the account may open in there. */
    if (chown(SEALED,pw->pw_uid,pw->pw_gid) || chown(WORK_DIR,0,pw->pw_gid) || chmod(WORK_DIR,0710)) return FAILED;
    pid_t pid=fork();
    if (!pid) {
        alarm(SEND_MOST);
        if (setgroups(0,NULL) || setgid(pw->pw_gid) || setuid(pw->pw_uid) || prctl(PR_SET_DUMPABLE,0) ||
            prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) || prctl(PR_SET_PDEATHSIG,SIGKILL)) _exit(FAILED);
        /* It needs the address and its key, and never what opens a file. */
        OPENSSL_cleanse(&c->seal,sizeof c->seal);
        _exit((int)post(c->url,c->key,made));
    }
    int status;
    if (pid<0) return FAILED;
    while (waitpid(pid,&status,0)<0) if (errno!=EINTR) return FAILED;
    return WIFEXITED(status) && WEXITSTATUS(status)<TROUBLES ? (enum Trouble)WEXITSTATUS(status) : NO_NET;
}

static enum Trouble once(Config *c,DriveState *s)
{
    struct timex t={.modes=0};
    if (adjtimex(&t)<0 || !clock_rule(t.status)) return NO_CLOCK;
    int fd=lock();
    if (fd<0 || flashing()) {
        if (fd>=0) close(fd);
        return BUSY;
    }
    s->busy=1;
    s->tried=(int64_t)time(NULL);
    tell(s);
    struct stat st;
    enum Trouble rc=pack(&c->seal,s->tried);
    if (!rc) rc=send_sealed(c,s->tried);
    if (!rc && !stat(SEALED,&st)) {
        char text[64];
        int n=snprintf(text,sizeof text,"%lld %lld\n",(long long)s->tried,(long long)st.st_size);
        write_file(LAST,text,(size_t)n);
        s->last=s->tried;
        s->size=st.st_size;
    }
    clear_work();
    close(fd);
    return rc;
}

static long boot(void)
{
    struct timespec t;
    return clock_gettime(CLOCK_BOOTTIME,&t) ? 0 : (long)t.tv_sec;
}

static long slot(int64_t when) { return (long)((when-OFFSET)/HALF); }

/* One copy for each half of the day. What a restart or a dead line missed is
 * made up for as soon as it works again. */
static int serve(void)
{
    Config c;
    DriveState s={.on=1};
    long wait=0,rest=REST_FIRST;
    if (!folders() || !load(&c)) return 1;
    prctl(PR_SET_DUMPABLE,0);
    last(&s);
    s.tried=s.last;
    for (;;sleep(TICK)) {
        struct stat st;
        int64_t wall=(int64_t)time(NULL);
        bool asked=!unlink(NOW);
        if (!stat(STAGED_DIR,&st) && wall-st.st_mtime>STAGED_MOST) {
            int fd=lock();
            if (fd>=0) { unstage(); close(fd); }
        }
        /* A last copy from the future came from a wrong clock. */
        bool due=s.trouble || s.last>wall || slot(s.last)<slot(wall);
        if (asked) rest=REST_FIRST;
        if (asked || (due && boot()>=wait)) {
            enum Trouble rc=once(&c,&s);
            if (rc && rc!=(enum Trouble)s.trouble) fprintf(stderr,"Copy for Google Drive: not done (%s)\n",names[rc]);
            if (!rc) fprintf(stderr,"Copy for Google Drive: saved, %lld bytes\n",(long long)s.size);
            s.busy=0;
            s.trouble=rc;
            /* The clock and another task need no patience. */
            if (!rc || rc==NO_CLOCK || rc==BUSY) rest=REST_FIRST;
            wait=boot()+(rc==NO_CLOCK || rc==BUSY ? REST_SOON : rest);
            if (rc && rc!=NO_CLOCK && rc!=BUSY) rest=rest*2>REST_MOST ? REST_MOST : rest*2;
            tell(&s);
        } else if (stat(DRIVE_STATE_FILE,&st)) tell(&s);
    }
}

static void service(const char *action)
{
    char *const args[]={SERVICE,(char *)action,NULL};
    run(args,NULL,NULL,0);
}

static void show_staged(const Info *i)
{
    printf("{\"made\":%lld,\"customers\":%lld,\"version\":\"%s\",\"release\":\"%s\",\"here\":%lld}",(long long)i->made,(long long)i->customers,
           i->version,i->release,(long long)count_customers());
}

static int status(void)
{
    Config c;
    DriveState s={0};
    Info i;
    bool on=load(&c);
    OPENSSL_cleanse(&c,sizeof c);
    if (!drive_state_read(&s)) last(&s);
    printf("{\"on\":%s,\"busy\":%s,\"tried\":%lld,\"last\":%lld,\"size\":%lld,\"trouble\":\"%s\",\"broken\":%s",on ? "true" : "false",
           on && (s.busy || !access(NOW,F_OK)) ? "true" : "false",(long long)s.tried,(long long)s.last,(long long)s.size,
           s.trouble>0 && s.trouble<TROUBLES ? names[s.trouble] : "",access(BROKEN,F_OK) ? "false" : "true");
    if (staged(&i)) {
        fputs(",\"staged\":",stdout);
        show_staged(&i);
    }
    puts("}");
    return 0;
}

/* A key that only this router and the owner's script know. */
static int prepare(void)
{
    char key[KEY_SIZE+1]={0};
    unsigned char raw[KEY_SIZE/2];
    int fd=open(KEY,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    bool ok=fd>=0 && read(fd,key,KEY_SIZE)==KEY_SIZE && strspn(key,"0123456789abcdef")==KEY_SIZE;
    if (fd>=0) close(fd);
    if (!ok) {
        if (RAND_bytes(raw,sizeof raw)!=1) return fail(FAILED);
        for (size_t i=0;i<sizeof raw;i++) sprintf(key+i*2,"%02x",raw[i]);
        if (!write_file(KEY,key,KEY_SIZE)) return fail(FAILED);
    }
    printf("{\"key\":\"%s\"}\n",key);
    return 0;
}

static const char *question(char *text,size_t size)
{
    size_t n=fread(text,1,size-1,stdin);
    text[n]=0;
    return n<size-1 && strlen(text)==n ? json_open(text) : NULL;
}

/* An empty passphrase keeps the one from before. */
static int save(const char *ask)
{
    Config c,old;
    char pass[PASS_MAX+1]={0};
    memset(&c,0,sizeof c);
    bool had=load(&old),ok=json_text(json_get(ask,"url"),c.url,sizeof c.url) && url_valid(c.url);
    enum Trouble rc=ok ? FINE : NO_SCRIPT;
    int fd=open(KEY,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (!rc && (fd<0 || read(fd,c.key,KEY_SIZE)!=KEY_SIZE)) rc=FAILED;
    if (fd>=0) close(fd);
    if (!rc && !json_text(json_get(ask,"pass"),pass,sizeof pass)) rc=WRONG_PASS;
    if (!rc && !*pass && had) c.seal=old.seal;
    else if (!rc && !seal_passphrase(pass)) rc=WRONG_PASS;
    else if (!rc && !seal_derive(&c.seal,pass,true)) rc=FAILED;
    memcpy(c.magic,mark,sizeof mark);
    if (!rc && !write_file(CONFIG,&c,sizeof c)) rc=FAILED;
    OPENSSL_cleanse(pass,sizeof pass);
    OPENSSL_cleanse(&c,sizeof c);
    OPENSSL_cleanse(&old,sizeof old);
    if (rc) return fail(rc);
    /* The first copy shows at once whether everything fits together. */
    unlink(DRIVE_STATE_FILE);
    write_file(NOW,"",0);
    service("restart");
    return status();
}

static int off(void)
{
    service("stop");
    clear_work();
    bool ok=true;
    static const char *const all[]={CONFIG,KEY,LAST,NOW,DRIVE_STATE_FILE};
    for (size_t i=0;i<sizeof all/sizeof *all;i++) ok=(!unlink(all[i]) || errno==ENOENT) && ok;
    return ok ? status() : fail(FAILED);
}

static int inspect(const char *ask)
{
    char pass[PASS_MAX+1];
    Info i;
    if (!json_text(json_get(ask,"pass"),pass,sizeof pass)) return fail(WRONG_PASS);
    int fd=lock();
    enum Trouble rc=fd<0 ? BUSY : unpack(UPLOAD,pass,&i);
    OPENSSL_cleanse(pass,sizeof pass);
    /* A wrong passphrase is typed again without a second upload. */
    if (fd>=0 && rc!=WRONG_PASS) unlink(UPLOAD);
    if (fd>=0) close(fd);
    if (rc) return fail(rc);
    show_staged(&i);
    putchar('\n');
    return 0;
}

static int drop(void)
{
    int fd=lock();
    if (fd<0) return fail(BUSY);
    unstage();
    unlink(UPLOAD);
    close(fd);
    return status();
}

/* made names the file that the owner has just looked at. */
static int restore(const char *ask)
{
    Info i;
    int64_t made;
    if (!json_number(json_get(ask,"made"),&made) || !staged(&i) || i.made!=made) return fail(NO_FILE);
    int fd=lock();
    if (fd<0) return fail(BUSY);
    fflush(stdout);
    pid_t pid=fork();
    if (!pid) {
        int null=open("/dev/null",O_RDWR|O_CLOEXEC);
        setsid();
        if (null<0 || dup2(null,0)<0 || dup2(null,1)<0 || dup2(null,2)<0) _exit(1);
        unlink(BROKEN);
        sleep(1);
        if (apply()) {
            write_file(BROKEN,"",0);
            _exit(1);
        }
        char *const args[]={REBOOT,NULL};
        run(args,NULL,NULL,0);
        _exit(0);
    }
    close(fd);
    if (pid<0) return fail(FAILED);
    puts("{\"restoring\":true}");
    return 0;
}

/* The same file without Google, by hand. Also what the tests of the image use. */
static int copy(const char *path)
{
    Config c;
    int fd=lock();
    if (fd<0 || !load(&c)) return 1;
    enum Trouble rc=pack(&c.seal,(int64_t)time(NULL));
    OPENSSL_cleanse(&c,sizeof c);
    char *const args[]={"/bin/mv",SEALED,(char *)path,NULL};
    bool ok=!rc && run(args,NULL,NULL,0);
    clear_work();
    if (!ok) {
        fprintf(stderr,"No copy (%s)\n",names[rc]);
        return 1;
    }
    return 0;
}

int main(int argc,char **argv)
{
    char text[4096];
    umask(0077);
    if (geteuid()) return 1;
    signal(SIGPIPE,SIG_IGN);
    if (argc==2 && !strcmp(argv[1],"list")) {
        puts("{\"status\":{},\"prepare\":{},\"save\":{\"url\":\"\",\"pass\":\"\"},\"now\":{},\"off\":{},\"inspect\":{\"pass\":\"\"},\"drop\":{},\"restore\":{\"made\":0}}");
        return 0;
    }
    if (!folders()) return 1;
    if (argc==2 && !strcmp(argv[1],"serve")) return serve();
    if (argc==2 && !strcmp(argv[1],"apply")) return (int)apply();
    if (argc==3 && !strcmp(argv[1],"copy")) return copy(argv[2]);
    if (argc!=3 || strcmp(argv[1],"call")) return 1;
    if (!strcmp(argv[2],"status")) return status();
    if (!strcmp(argv[2],"prepare")) return prepare();
    if (!strcmp(argv[2],"now")) return access(CONFIG,F_OK) ? fail(NO_SCRIPT) : write_file(NOW,"",0) ? status() : fail(FAILED);
    if (!strcmp(argv[2],"off")) return off();
    if (!strcmp(argv[2],"drop")) return drop();
    int (*const act)(const char *)=!strcmp(argv[2],"save") ? save : !strcmp(argv[2],"inspect") ? inspect : !strcmp(argv[2],"restore") ? restore : NULL;
    if (!act) return 1;
    const char *ask=question(text,sizeof text);
    int rc=ask ? act(ask) : fail(FAILED);
    OPENSSL_cleanse(text,sizeof text);
    return rc;
}
