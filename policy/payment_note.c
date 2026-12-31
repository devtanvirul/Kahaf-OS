#include "payment_note.h"
#include <string.h>

static bool there(sqlite3 *db,const char *table)
{
    return sqlite3_table_column_metadata(db,"main",table,NULL,NULL,NULL,NULL,NULL,NULL)==SQLITE_OK;
}

int note_init(sqlite3 *db)
{
    if (!there(db,"customer_card") && sqlite3_exec(db,CARD_SCHEMA,NULL,NULL,NULL)) return DB_ERROR;
    if (!there(db,"device_label") && sqlite3_exec(db,LABEL_SCHEMA,NULL,NULL,NULL)) return DB_ERROR;
    if (!there(db,"receipt_edit") && sqlite3_exec(db,EDIT_SCHEMA,NULL,NULL,NULL)) return DB_ERROR;
    return sqlite3_exec(db,
        "CREATE TABLE IF NOT EXISTS payment_note("
        "id INTEGER NOT NULL,rev INTEGER NOT NULL,method INTEGER NOT NULL CHECK(method BETWEEN 1 AND 5),"
        "reference TEXT NOT NULL CHECK(length(CAST(reference AS BLOB))<=192),"
        "PRIMARY KEY(id,rev),FOREIGN KEY(id,rev) REFERENCES ledger(id,rev)) STRICT, WITHOUT ROWID",
        NULL,NULL,NULL) ? DB_ERROR : OK;
}

/* Match the original input's maxlength=64 UTF-16 code units, rejecting
 * malformed UTF-8 and display-control characters before persistence. */
bool note_valid(const PaymentNote *note)
{
    return note && note->method && note->method<=5 &&
        panel_text(note->reference,sizeof note->reference,64);
}

bool panel_text(const char *text,size_t capacity,int limit)
{
    if (!text || !memchr(text,0,capacity)) return false;
    const unsigned char *s=(const unsigned char *)text;
    int units=0;
    while (*s) {
        unsigned cp=*s++,min=0;
        int remaining=0;
        if (cp>=0xf0 && cp<=0xf4) { remaining=3; cp&=7; min=65536; }
        else if (cp>=0xe0 && cp<=0xef) { remaining=2; cp&=15; min=2048; }
        else if (cp>=0xc2 && cp<=0xdf) { remaining=1; cp&=31; min=128; }
        else if (cp>=128) return false;
        while (remaining--) {
            if ((*s&192)!=128) return false;
            cp=(cp<<6)|(*s++&63);
        }
        if (cp<min || cp<32 || (cp>=127 && cp<=159) || (cp>=0xd800 && cp<=0xdfff) ||
            cp>0x10ffff || (cp>=0x2028 && cp<=0x202e) || (cp>=0x2066 && cp<=0x2069))
            return false;
        units+=cp>65535 ? 2 : 1;
        if (units>limit) return false;
    }
    return true;
}

int note_read(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 revision,PaymentNote *out)
{
    *out=(PaymentNote){0};
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT coalesce(" EDITED("method") ",n.method),coalesce(" EDITED("reference") ",n.reference) FROM ledger p LEFT JOIN payment_note n "
                    "ON n.id=p.id AND n.rev=p.rev WHERE p.id=?1 AND p.rev=?2 AND p.op IN (1,2)";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    int rc=DB_ERROR;
    if (!sqlite3_bind_int64(q,1,owner) && !sqlite3_bind_int64(q,2,revision)) {
        int step=sqlite3_step(q);
        if (step==SQLITE_DONE) rc=MISSING;
        if (step==SQLITE_ROW) {
            if (sqlite3_column_type(q,0)==SQLITE_NULL) rc=OK;
            else {
                int method=sqlite3_column_int(q,0);
                const unsigned char *text=sqlite3_column_text(q,1);
                int n=sqlite3_column_bytes(q,1);
                if (text && n>=0 && n<=NOTE_BYTES && !memchr(text,0,n) && method>=1 && method<=5) {
                    out->method=(unsigned char)method;
                    memcpy(out->reference,text,n);
                    if (note_valid(out)) rc=OK;
                }
            }
        }
    }
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

/* Called only from the confirmation transaction, before COMMIT. */
int note_save(sqlite3 *db,const Entry *entry,bool exists,const void *context)
{
    const PaymentNote *note=context;
    if (sqlite3_get_autocommit(db) || !note_valid(note) ||
        (entry->op!=PAY && entry->op!=CORRECT)) return BAD_INPUT;
    sqlite3_int64 id=entry->account.id,rev=entry->account.revision;
    if (exists) {
        PaymentNote previous;
        int rc=note_read(db,id,rev,&previous);
        if (rc) return rc;
        return previous.method==note->method && !strcmp(previous.reference,note->reference) ? OK : STALE;
    }
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"INSERT INTO payment_note(id,rev,method,reference) VALUES(?,?,?,?)",
                           -1,&q,NULL)) return DB_ERROR;
    bool ok=!sqlite3_bind_int64(q,1,id) && !sqlite3_bind_int64(q,2,rev) &&
        !sqlite3_bind_int(q,3,note->method) &&
        !sqlite3_bind_text(q,4,note->reference,-1,SQLITE_TRANSIENT) && sqlite3_step(q)==SQLITE_DONE;
    return sqlite3_finalize(q) || !ok ? DB_ERROR : OK;
}
