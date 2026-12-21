#define _POSIX_C_SOURCE 200809L
#include "report_service.h"
#include "../native/credentials.h"
#include <openssl/crypto.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static bool open_reader(const char *name,sqlite3 **out)
{
    struct stat st;
    if (lstat(name,&st) || !S_ISREG(st.st_mode) || st.st_uid!=geteuid() ||
        st.st_nlink!=1 || (st.st_mode&0077)) return false;
    return !sqlite3_open_v2(name,out,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL) &&
        sqlite3_db_readonly(*out,"main")==1 &&
        !sqlite3_exec(*out,"PRAGMA query_only=ON; PRAGMA trusted_schema=OFF",NULL,NULL,NULL);
}

static bool valid_stores(ReportService *s)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT application_id,user_version FROM pragma_application_id,"
        "pragma_user_version WHERE (SELECT count(*) FROM sqlite_schema WHERE type='table' "
        "AND name IN ('customer','device','ledger','audit'))=4";
    bool ok=!sqlite3_prepare_v2(s->billing,sql,-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW &&
        sqlite3_column_int64(q,0)==1262572358 && sqlite3_column_int(q,1)==2;
    sqlite3_finalize(q);
    if (!ok) return false;
    sql="SELECT count(*) FROM sqlite_schema WHERE type='table' AND name IN "
        "('usage_daily','usage_cursor','usage_source','usage_retired','usage_pending')";
    ok=!sqlite3_prepare_v2(s->ledger,sql,-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW &&
        sqlite3_column_int(q,0)==5;
    sqlite3_finalize(q);
    return ok;
}

static size_t dispatch(void *ctx,unsigned char *in,size_t n,unsigned char *out)
{
    struct timespec elapsed,wall;
    if (clock_gettime(CLOCK_MONOTONIC,&elapsed) || clock_gettime(CLOCK_REALTIME,&wall)) {
        out[0]=5;
        return 1;
    }
    return report_request(ctx,in,n,out,elapsed.tv_sec,wall.tv_sec);
}

/* Isolated lab executable. No network endpoint or production startup hook. */
int main(int argc,char **argv)
{
    if (argc!=3 || !geteuid() || !getegid() || argv[1][0]!='/' || argv[2][0]!='/') return 1;
    umask(0077);
    int dir=state_lock(argv[1]);
    if (dir<0) return 1;
    ReportService s={0};
    bool ok=load_verifier(&s.verifier) && open_reader("billing.db",&s.billing) &&
        open_reader("usage.db",&s.ledger) &&
        valid_stores(&s) && service_loop(argv[2],dispatch,&s);
    if (s.billing) sqlite3_close(s.billing);
    if (s.ledger) sqlite3_close(s.ledger);
    OPENSSL_cleanse(&s,sizeof s);
    close(dir);
    return ok ? 0 : 1;
}
