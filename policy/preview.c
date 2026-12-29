#define _GNU_SOURCE
#include "preview.h"
#include "portal_settings.h"
#include "payqr.h"
#include <openssl/crypto.h>
#include <stdlib.h>
#include <string.h>

/* The page that portal/portal.c would send, from the same functions. */
static int page(sqlite3 *db,sqlite3_int64 owner,int today,enum PreviewKind *kind,char **body,size_t *size)
{
    Binding b;
    Notice notice;
    PortalSettings settings;
    PortalPrefs prefs;
    char scratch[PORTAL_MAX+1];
    int rc=registry_next_device(db,owner,0,&b);
    if (rc==MISSING) {
        /* A customer without a device and an unknown one differ. */
        Profile p;
        *kind=PREVIEW_NO_DEVICE;
        return registry_profile(db,owner,&p);
    }
    if (rc) return rc;
    Station station={.owner=owner,.device=b.id};
    memcpy(station.mac,b.mac,sizeof station.mac);
    rc=portal_display(db,&station,today,&notice,&settings);
    *kind=rc==CLOCK_BACK ? PREVIEW_CLOCK : notice.access==ALLOW ? PREVIEW_OPEN :
        notice.access==DENY ? PREVIEW_BLOCKED : PREVIEW_PAGE;
    if (rc==CLOCK_BACK) return OK;
    if (rc || (*kind!=PREVIEW_PAGE && portal_settings_read(db,&settings))) return rc ? rc : DB_ERROR;
    if (!portal_decode(settings.data,scratch,&prefs)) return DB_ERROR;
    PayQr qr;
    (void)payqr_read(&qr);
    prefs.qr=&qr;
    static Words words;
    (void)words_read(&words);
    prefs.words=&words;
    FILE *f=open_memstream(body,size);
    if (!f) return DB_ERROR;
    rc=*kind==PREVIEW_OPEN ? portal_render_on(f,&notice,&prefs,false) :
        *kind==PREVIEW_BLOCKED ? portal_render_off(f,&prefs,&notice,NULL,GUEST_NONE) : portal_render(f,&notice,&prefs);
    if (fclose(f) || rc || !*size || *size>65535) return DB_ERROR;
    return OK;
}

size_t preview_request(Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                       int64_t now,int today)
{
    out[0]=4;
    if (n!=76) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    uint64_t owner=0;
    for (int i=0;i<8;i++) owner=owner<<8|in[66+i];
    size_t offset=(size_t)in[74]<<8|in[75],size=0;
    if (!owner || owner>INT64_MAX) return 1;
    enum PreviewKind kind=PREVIEW_OPEN;
    char *body=NULL;
    int rc=page(db,(sqlite3_int64)owner,today,&kind,&body,&size);
    if (!rc && (size ? offset>=size : offset!=0)) rc=BAD_INPUT;
    if (rc) {
        free(body);
        out[0]=rc==MISSING || rc==BAD_INPUT ? 4 : 5;
        return 1;
    }
    uint32_t mark=2166136261U^(uint32_t)today;
    for (size_t i=0;i<size;i++) mark=(mark^(unsigned char)body[i])*16777619U;
    memset(out,0,PREVIEW_REPLY);
    out[1]=(unsigned char)kind;
    out[2]=(unsigned char)(size>>8);
    out[3]=(unsigned char)size;
    for (int i=0;i<4;i++) out[4+i]=(unsigned char)(mark>>(24-8*i));
    if (size) memcpy(out+8,body+offset,size-offset<PREVIEW_PART ? size-offset : PREVIEW_PART);
    free(body);
    return PREVIEW_REPLY;
}
