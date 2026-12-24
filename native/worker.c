#define _GNU_SOURCE
#include "credentials.h"
#include "refuse.h"
#include "service.h"
#include "status.h"
#include <errno.h>
#include <openssl/crypto.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

_Static_assert(sizeof(Ticket)==64,"unsupported ticket");
enum { LOGIN=1, LOGOUT, CUSTOMERS, DEVICES };
enum { SUCCESS=0, END=1, DENIED=2, WAIT=3, INVALID_FRAME=4, UNAVAILABLE=5 };


typedef struct {
    Admin admin;
    Verifier verifier;
    sqlite3 *db;
    StatusLinks links;
} Worker;

static bool open_store(Worker *w)
{
    struct stat st;
    if (!load_verifier(&w->verifier) || lstat("billing.db",&st) ||
        !S_ISREG(st.st_mode) || st.st_uid!=geteuid() || st.st_nlink!=1) return false;
    if (sqlite3_open_v2("billing.db",&w->db,SQLITE_OPEN_READONLY,NULL) ||
        sqlite3_exec(w->db,"PRAGMA query_only=ON; PRAGMA trusted_schema=OFF",NULL,NULL,NULL))
        return false;
    sqlite3_stmt *s=NULL;
    const char *sql="SELECT application_id,user_version FROM pragma_application_id,"
        "pragma_user_version WHERE (SELECT count(*) FROM sqlite_schema WHERE type='table' "
        "AND name IN ('customer','device','ledger','audit'))=4";
    bool ok=!sqlite3_prepare_v2(w->db,sql,-1,&s,NULL) && sqlite3_step(s)==SQLITE_ROW &&
        sqlite3_column_int64(s,0)==1262572358 && sqlite3_column_int64(s,1)==2;
    sqlite3_finalize(s);
    return ok;
}

static int64_t number(const unsigned char *src)
{
    if (src[0]&128) return -1;
    int64_t v=0;
    for (int i=0;i<8;i++) v=v*256+src[i];
    return v;
}

static void encode(unsigned char *dest, uint64_t value)
{
    for (int i=7;i>=0;i--) {
        dest[i]=(unsigned char)value;
        value>>=8;
    }
}

static int business_day(void)
{
    time_t t=time(NULL);
    struct tm local;
    if (t<0 || !localtime_r(&t,&local) || local.tm_year<100 || local.tm_year>8099) return 0;
    return (local.tm_year+1900)*10000+(local.tm_mon+1)*100+local.tm_mday;
}

static size_t dispatch(void *ctx, unsigned char *in, size_t n, unsigned char *out)
{
    Worker *w=ctx;
    out[0]=INVALID_FRAME;
    if (n<2 || in[0]!=1) return 1;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) {
        out[0]=UNAVAILABLE;
        return 1;
    }
    if (in[1]>=STATUS_SYSTEM && in[1]<=STATUS_CUSTOMERS)
        return status_request(&w->links,&w->admin,w->db,in,n,out,ts.tv_sec,business_day());
    int rc;
    size_t len=1;
    Ticket ticket={0};
    if (in[1]==LOGIN) {
        if (memchr(in+2,0,n-2)) return 1;
        in[n]=0;
        rc=admin_login(&w->admin,&w->verifier,(char *)in+2,ts.tv_sec,&ticket);
        if (!rc) {
            memcpy(out+1,&ticket,sizeof ticket);
            len+=sizeof ticket;
        }
    } else {
        if (n<66) return 1;
        memcpy(&ticket,in+2,sizeof ticket);
        if (in[1]==LOGOUT && n==66) {
            rc=admin_logout(&w->admin,&ticket,ts.tv_sec);
        } else if (in[1]==CUSTOMERS && n==74) {
            CustomerView row;
            rc=admin_next_customer(&w->admin,&ticket,ts.tv_sec,w->db,number(in+66),&row);
            if (!rc) {
                Plan p=row.account.plan;
                enum State state=billing_state(&p,business_day());
                int64_t fields[]={row.profile.id,row.profile.count,row.profile.cap,p.fee,p.end,state};
                for (int i=0;i<6;i++) encode(out+1+8*i,fields[i]);
                memcpy(out+49,row.profile.name,129);
                memcpy(out+178,row.profile.phone,33);
                len=211;
            }
        } else if (in[1]==DEVICES && n==82) {
            Binding b;
            rc=admin_next_device(&w->admin,&ticket,ts.tv_sec,w->db,
                                 number(in+66),number(in+74),&b);
            if (!rc) {
                encode(out+1,b.id);
                memcpy(out+9,b.mac,12);
                len=21;
            }
        } else rc=BAD_INPUT;
    }
    OPENSSL_cleanse(&ticket,sizeof ticket);
    switch (rc) {
    case OK: out[0]=SUCCESS; return len;
    case MISSING: out[0]=END; break;
    case FORBIDDEN: out[0]=DENIED; break;
    case THROTTLED: out[0]=WAIT; break;
    case BAD_INPUT: break;
    default: out[0]=UNAVAILABLE;
    }
    return 1;
}

/* No address or port. The supervisor passes a connected socket on stdin. */
static bool trusted_peer(struct ucred *peer)
{
    int type=0, enable=1;
    socklen_t size=sizeof type;
    if (getsockopt(0,SOL_SOCKET,SO_TYPE,&type,&size) || type!=SOCK_SEQPACKET) return false;
    size=sizeof *peer;
    return !getsockopt(0,SOL_SOCKET,SO_PEERCRED,peer,&size) && size==sizeof *peer &&
        peer->pid==getppid() && peer->uid==geteuid() &&
        !setsockopt(0,SOL_SOCKET,SO_PASSCRED,&enable,sizeof enable);
}

static bool serve(Worker *w)
{
    struct ucred parent;
    if (!trusted_peer(&parent) || !open_store(w) || send(0,"K1",2,MSG_NOSIGNAL)!=2)
        return false;
    for (;;) {
        unsigned char in[INPUT+1],out[OUTPUT]={0};
        struct iovec io={in,INPUT};
        union { struct cmsghdr align; unsigned char bytes[CMSG_SPACE(sizeof parent)]; } buf;
        struct msghdr msg={.msg_iov=&io,.msg_iovlen=1,.msg_control=buf.bytes,
                            .msg_controllen=sizeof buf.bytes};
        ssize_t n=recvmsg(0,&msg,MSG_CMSG_CLOEXEC);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return n==0;
        struct cmsghdr *c=CMSG_FIRSTHDR(&msg);
        if (!c || c->cmsg_level!=SOL_SOCKET || c->cmsg_type!=SCM_CREDENTIALS ||
            c->cmsg_len!=CMSG_LEN(sizeof parent) || (msg.msg_flags&MSG_CTRUNC)) return false;
        struct ucred sender;
        memcpy(&sender,CMSG_DATA(c),sizeof sender);
        if (sender.pid!=parent.pid || sender.uid!=parent.uid || sender.gid!=parent.gid)
            return false;
        out[0]=INVALID_FRAME;
        size_t len=(msg.msg_flags&MSG_TRUNC) ? 1 : dispatch(w,in,(size_t)n,out);
        OPENSSL_cleanse(in,sizeof in);
        ssize_t sent=send(0,out,len,MSG_NOSIGNAL);
        OPENSSL_cleanse(out,sizeof out);
        if (sent!=(ssize_t)len) return false;
    }
}

int main(int argc,char **argv)
{
    bool daemon=argc>=2 && !strcmp(argv[1],"service");
    bool tls=argc>=2 && (!strcmp(argv[1],"tls-init") || !strcmp(argv[1],"tls-rotate"));
    bool authority=argc>=2 && (!strcmp(argv[1],"ca-init") || !strcmp(argv[1],"ca-rotate"));
    /* Optional management, customer and WAN device names for the overview. */
    bool named=daemon && argc==7;
    /* tls: an authority that signs. authority: a second address. */
    bool more=(tls || authority) && argc==5;
    if (!named && !more && argc!=((daemon || tls || authority) ? 4 : 3)) return 2;
    if (daemon && (!geteuid() || !getegid() || argv[2][0]!='/')) return 1;
    umask(0077);
    int dir=state_lock(argv[2]);
    if (dir<0) return daemon ? refuse("kahaf","the folder of the records is missing, belongs to another account, is open to others, or is in use") : 1;
    bool ok;
    if (daemon || !strcmp(argv[1],"serve")) {
        Worker w={0};
        if (named) status_links(&w.links,argv+4);
        bool ready=!daemon || open_store(&w);
        if (!ready) (void)refuse("kahaf","the owner account or the records cannot be opened");
        ok=ready && (daemon ? service_loop(argv[3],dispatch,&w) : serve(&w));
        if (w.db) sqlite3_close(w.db);
        OPENSSL_cleanse(&w,sizeof w);
    } else if (!strcmp(argv[1],"browser-recover")) {
        /* The state lock excludes an active service. Require an intact v2
         * store and existing verifier, never create recovery state. */
        Worker w={0};
        ok=open_store(&w);
        if (w.db && sqlite3_close(w.db)!=SQLITE_OK) ok=false;
        OPENSSL_cleanse(&w,sizeof w);
        if (ok) ok=provision(dir,"rotate");
    } else if (tls) {
        ok=tls_identity(dir,argv[3],!strcmp(argv[1],"tls-rotate"),more ? argv[4] : NULL);
    } else if (authority) {
        ok=tls_authority(dir,(const char *const *)(argv+3),argc-3,!strcmp(argv[1],"ca-rotate"));
    } else if (!strcmp(argv[1],"ca-end")) {
        ok=tls_authority_end(dir);
    } else if (!strcmp(argv[1],"bootstrap")) ok=bootstrap(dir);
    else ok=provision(dir,argv[1]);
    close(dir);
    return ok ? 0 : 1;
}
