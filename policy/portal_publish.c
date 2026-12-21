/* Trusted, offline lab bridge. Only settings cross this pipe. Neither
 * operation is exposed by the customer HTTP or admin HTTPS listener. */
#include "portal_settings.h"
#include <stdint.h>
#include <string.h>
#include <unistd.h>

static int export_settings(sqlite3 *db)
{
    PortalSettings s;
    if (portal_settings_read(db,&s)) return DB_ERROR;
    unsigned char header[10];
    uint64_t rev=(uint64_t)s.revision;
    size_t n=strlen(s.data);
    for (int i=7;i>=0;i--,rev>>=8) header[i]=(unsigned char)rev;
    header[8]=(unsigned char)(n>>8);
    header[9]=(unsigned char)n;
    return fwrite(header,1,sizeof header,stdout)==sizeof header &&
        fwrite(s.data,1,n,stdout)==n && !fflush(stdout) ? OK : DB_ERROR;
}

static int import_settings(sqlite3 *db)
{
    unsigned char header[10];
    if (fread(header,1,sizeof header,stdin)!=sizeof header) return BAD_INPUT;
    uint64_t rev=0;
    for (int i=0;i<8;i++) rev=(rev<<8)|header[i];
    size_t n=(size_t)header[8]*256+header[9];
    PortalSettings s={0};
    if (!rev || rev>INT64_MAX || !n || n>PORTAL_MAX ||
        fread(s.data,1,n,stdin)!=n || memchr(s.data,0,n) ||
        fgetc(stdin)!=EOF || ferror(stdin)) return BAD_INPUT;
    s.revision=(sqlite3_int64)rev;
    return portal_settings_publish(db,&s);
}

int main(int argc,char **argv)
{
    if (!getuid() || !geteuid() || argc!=2) return 1;
    bool exporting=!strcmp(argv[1],"export");
    if (!exporting && strcmp(argv[1],"import")) return 1;
    sqlite3 *db=NULL;
    if (store_open(exporting ? "payments-lab.db" : "portal-lab.db",false,&db)) return 1;
    int rc=exporting ? export_settings(db) : import_settings(db);
    return !sqlite3_close(db) && !rc ? 0 : 1;
}
