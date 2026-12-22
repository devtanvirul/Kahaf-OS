#define _POSIX_C_SOURCE 200809L
#include "mode_service.h"
#include "../native/credentials.h"
#include "../native/service.h"
#include <openssl/crypto.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

_Static_assert(sizeof(Ticket)==64,"ticket layout");
enum { LOGIN=1, READ_MODE=2, SET_MODE=3, LOGOUT=4 };
enum { DENIED=1, REFRESH=2, RESTORED=3, UNAVAILABLE=4 };

typedef struct {
    Admin admin;
    Verifier verifier;
    sqlite3 *db;
    const ModeDriver *driver;
    bool stopped;
} Worker;

static bool private_state(Worker *w)
{
    struct stat st;
    int moved=1;
    Verifier check={0};
    bool ok=!stat(".",&st) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        !lstat("policy-mode.db",&st) && S_ISREG(st.st_mode) && st.st_nlink==1 &&
        st.st_uid==geteuid() && !(st.st_mode&0077) &&
        !sqlite3_file_control(w->db,"main",SQLITE_FCNTL_HAS_MOVED,&moved) && !moved &&
        load_verifier(&check) && !CRYPTO_memcmp(&check,&w->verifier,sizeof check);
    OPENSSL_cleanse(&check,sizeof check);
    return ok;
}

/* Recheck private state at the release boundary as well as on entry.
 * A verifier rotation during a slow installation must keep traffic held. */
static bool hold(void *ctx)
{
    Worker *w=ctx;
    return w->driver->hold(w->driver->ctx);
}

static bool install(void *ctx,enum PolicyMode mode)
{
    Worker *w=ctx;
    return private_state(w) && w->driver->install(w->driver->ctx,mode);
}

static bool release(void *ctx)
{
    Worker *w=ctx;
    return private_state(w) && w->driver->release(w->driver->ctx);
}

static size_t stop(Worker *w,unsigned char *out)
{
    OPENSSL_cleanse(&w->admin,sizeof w->admin);
    w->stopped=true;
    w->driver->hold(w->driver->ctx);
    out[0]=UNAVAILABLE;
    return 1;
}

static size_t request(void *ctx,unsigned char *in,size_t n,unsigned char *out)
{
    Worker *w=ctx;
    struct timespec now;
    out[0]=UNAVAILABLE;
    if (w->stopped) return 1;
    if (!private_state(w) || clock_gettime(CLOCK_MONOTONIC,&now)) return stop(w,out);
    out[0]=DENIED;
    if (n<2 || in[0]!=1) return 1;
    Ticket ticket={0};
    if (in[1]==LOGIN) {
        if (n<14 || n>258 || memchr(in+2,0,n-2)) return 1;
        /* service_loop allocates one spare byte for oversize detection. */
        in[n]=0;
        int rc=admin_login(&w->admin,&w->verifier,(char *)in+2,now.tv_sec,&ticket);
        if (rc==OK) {
            out[0]=0;
            memcpy(out+1,&ticket,sizeof ticket);
        }
        OPENSSL_cleanse(&ticket,sizeof ticket);
        return rc==OK ? 65 : 1;
    }
    if (n<66) return 1;
    memcpy(&ticket,in+2,sizeof ticket);
    int rc=FORBIDDEN;
    ModeState state;
    if (n==66 && in[1]==LOGOUT)
        rc=admin_logout(&w->admin,&ticket,now.tv_sec);
    if (n==66 && in[1]==READ_MODE)
        rc=mode_read(w->db,&w->admin,&ticket,now.tv_sec,&state);
    if (n==75 && in[1]==SET_MODE && in[66]<128 && in[74]<=1) {
        sqlite3_int64 rev=0;
        for (size_t i=66;i<74;i++) rev=rev*256+in[i];
        ModeDriver guarded={w,hold,install,release};
        rc=mode_change(w->db,&w->admin,&ticket,now.tv_sec,rev,(enum PolicyMode)in[74],&guarded);
    }
    OPENSSL_cleanse(&ticket,sizeof ticket);
    if (rc==MODE_RECOVERY_REQUIRED || rc==DB_ERROR || !private_state(w)) return stop(w,out);
    if (rc==STALE) out[0]=REFRESH;
    if (rc==MODE_ROLLED_BACK) out[0]=RESTORED;
    if (rc!=OK) return 1;
    out[0]=0;
    if (in[1]!=READ_MODE) return 1;
    for (int i=8;i>=1;i--) {
        out[i]=(unsigned char)state.revision;
        state.revision>>=8;
    }
    out[9]=(unsigned char)state.mode;
    return 10;
}

bool mode_serve(const char *state,const char *runtime,const ModeDriver *driver)
{
    if (!driver || !driver->hold || !driver->install || !driver->release ||
        !state || !runtime || *state!='/' || *runtime!='/' || !geteuid() || !getegid())
        return false;
    umask(0077);
    int dir=state_lock(state);
    if (dir<0) return false;
    Worker w={.driver=driver};
    ModeDriver guarded={&w,hold,install,release};
    bool ok=load_verifier(&w.verifier) && mode_open(false,&w.db)==OK &&
        private_state(&w) && mode_recover(w.db,&guarded)==OK &&
        service_loop(runtime,request,&w) && !w.stopped;
    if (w.db) sqlite3_close(w.db);
    OPENSSL_cleanse(&w,sizeof w);
    close(dir);
    return ok;
}
