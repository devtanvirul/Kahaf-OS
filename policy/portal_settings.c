#include "portal_settings.h"
#include <string.h>

#define FIRST_GRACE "আপনার মাসিক বিল বাকি আছে। সংযোগ চালু রাখতে নিচের তারিখের মধ্যে বিল পরিশোধ করুন।"
static const char defaults[]="Kahaf OS\037\037\037"
    "বিল পরিশোধের সময় হয়েছে\037" FIRST_GRACE "\037"
    "ইন্টারনেটের মেয়াদ শেষ\037আপনার ইন্টারনেট ব্যবহারের মেয়াদ শেষ হয়েছে। সংযোগ আবার চালু করতে অনুগ্রহ করে বিল পরিশোধ করুন।\0370";

bool portal_decode(const char *data,char scratch[PORTAL_MAX+1],PortalPrefs *view)
{
    if (!data || !scratch || !view) return false;
    size_t n=0;
    while (n<=PORTAL_MAX && data[n]) n++;
    if (n>PORTAL_MAX) return false;
    memcpy(scratch,data,n+1);
    char *s=scratch;
    const char *parts[7];
    for (int i=0;i<7;i++) {
        parts[i]=s;
        s=strchr(s,31);
        if (!s) return false;
        *s++=0;
    }
    if (*s!='0' && *s!='1') return false;
    const char *title="আপনার ইন্টারনেট এখনও সচল হয়নি",*message="আপনার ইন্টারনেট সক্রিয় করতে যোগাযোগ করুন।";
    int seconds=CLOSE_AFTER;
    if (s[1]) {
        char *next=s[1]==31 ? strchr(s+2,31) : NULL,*last=next ? strchr(next+1,31) : NULL;
        if (!next) return false;
        *next=0;
        title=s+2;
        message=next+1;
        if (last) {
            *last++=0;
            if (last[0]<'1' || last[0]>'9' || (last[1] && (last[1]<'0' || last[1]>'9' || last[2]))) return false;
            seconds=last[1] ? (last[0]-'0')*10+last[1]-'0' : last[0]-'0';
        }
    }
    if (!strcmp(parts[4],FIRST_GRACE)) {
        parts[4]="প্রিয় {name}, আপনার বিল পরিশোধের তারিখ ছিল {due}। {days} দিন পার হয়ে গেছে। "
            "সংযোগ চালু রাখতে আগামী {left} দিনের মধ্যে {bill} পরিশোধ করুন।";
    }
    *view=(PortalPrefs){parts[0],parts[1],parts[2],parts[3],parts[4],parts[5],parts[6],*s=='1',title,message,seconds,NULL,NULL};
    return portal_valid(view);
}

int portal_settings_init(sqlite3 *db)
{
    if (sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS portal_settings("
        "id INTEGER PRIMARY KEY CHECK(id=1), revision INTEGER NOT NULL CHECK(revision>0),"
        "payload TEXT NOT NULL CHECK(length(CAST(payload AS BLOB)) BETWEEN 1 AND 5150)) STRICT",
        NULL,NULL,NULL)) return DB_ERROR;
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"INSERT INTO portal_settings VALUES(1,1,?) ON CONFLICT(id) DO NOTHING",
        -1,&q,NULL)) return DB_ERROR;
    bool ok=!sqlite3_bind_text(q,1,defaults,-1,SQLITE_TRANSIENT) && sqlite3_step(q)==SQLITE_DONE;
    return !sqlite3_finalize(q) && ok ? OK : DB_ERROR;
}

int portal_settings_read(sqlite3 *db,PortalSettings *out)
{
    sqlite3_stmt *q=NULL;
    *out=(PortalSettings){0};
    if (sqlite3_prepare_v2(db,"SELECT revision,payload FROM portal_settings WHERE id=1",-1,&q,NULL))
        return DB_ERROR;
    bool ok=false;
    if (sqlite3_step(q)==SQLITE_ROW) {
        int n=sqlite3_column_bytes(q,1);
        const unsigned char *data=sqlite3_column_text(q,1);
        if (data && n>0 && n<=PORTAL_MAX && !memchr(data,0,n)) {
            memcpy(out->data,data,n);
            out->revision=sqlite3_column_int64(q,0);
            char scratch[PORTAL_MAX+1];
            PortalPrefs view;
            ok=out->revision>0 && portal_decode(out->data,scratch,&view);
        }
    }
    return !sqlite3_finalize(q) && ok ? OK : DB_ERROR;
}

int portal_settings_save(sqlite3 *db,const PortalSettings *reviewed)
{
    char scratch[PORTAL_MAX+1];
    PortalPrefs view;
    if (!reviewed || reviewed->revision<1 || reviewed->revision==INT64_MAX ||
        !portal_decode(reviewed->data,scratch,&view)) return BAD_INPUT;
    sqlite3_stmt *q=NULL;
    if (!sqlite3_get_autocommit(db) || sqlite3_prepare_v2(db,
        "UPDATE portal_settings SET revision=revision+1,payload=? WHERE id=1 AND revision=?",
        -1,&q,NULL)) return DB_ERROR;
    bool ok=!sqlite3_bind_text(q,1,reviewed->data,-1,SQLITE_TRANSIENT) &&
        !sqlite3_bind_int64(q,2,reviewed->revision) && sqlite3_step(q)==SQLITE_DONE;
    if (sqlite3_finalize(q) || !ok) return DB_ERROR;
    return sqlite3_changes(db)==1 ? OK : STALE;
}

/* Trusted publication into a separate existing lab store. A retry is
 * harmless, and a delayed publication cannot replace a newer revision. */
int portal_settings_publish(sqlite3 *db,const PortalSettings *published)
{
    char scratch[PORTAL_MAX+1];
    PortalPrefs view;
    if (!published || published->revision<1 ||
        !portal_decode(published->data,scratch,&view)) return BAD_INPUT;
    sqlite3_stmt *q=NULL;
    if (!sqlite3_get_autocommit(db) || sqlite3_prepare_v2(db,
        "UPDATE portal_settings SET revision=?,payload=? WHERE id=1 AND revision<?",
        -1,&q,NULL)) return DB_ERROR;
    bool ok=!sqlite3_bind_int64(q,1,published->revision) &&
        !sqlite3_bind_text(q,2,published->data,-1,SQLITE_TRANSIENT) &&
        !sqlite3_bind_int64(q,3,published->revision) && sqlite3_step(q)==SQLITE_DONE;
    if (sqlite3_finalize(q) || !ok) return DB_ERROR;
    if (sqlite3_changes(db)==1) return OK;
    PortalSettings current;
    if (portal_settings_read(db,&current)) return DB_ERROR;
    return current.revision==published->revision &&
        !strcmp(current.data,published->data) ? OK : STALE;
}
