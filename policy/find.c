#include "find.h"
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>

/* The same letter can be stored in two ways. Bring Bengali letters to the form
 * that browsers send (Unicode NFC) and make Latin letters small. Bengali digits
 * and non-breaking spaces become the usual ones. The result is at most twice as
 * long. */
static void fold(const char *in,char *out)
{
    static const struct { const char *from,*to; } same[]={
        {"\xE0\xA7\x9C","\xE0\xA6\xA1\xE0\xA6\xBC"}, /* rra */
        {"\xE0\xA7\x9D","\xE0\xA6\xA2\xE0\xA6\xBC"}, /* rha */
        {"\xE0\xA7\x9F","\xE0\xA6\xAF\xE0\xA6\xBC"}, /* yya */
        {"\xE0\xA7\x87\xE0\xA6\xBE","\xE0\xA7\x8B"}, /* vowel sign o */
        {"\xE0\xA7\x87\xE0\xA7\x97","\xE0\xA7\x8C"}, /* vowel sign au */
        {"\xC2\xA0"," "}, {"\xE2\x80\xAF"," "},
    };
    while (*in) {
        size_t i=0,count=sizeof same/sizeof *same;
        while (i<count && strncmp(in,same[i].from,strlen(same[i].from))) i++;
        if (i<count) {
            size_t size=strlen(same[i].to);
            memcpy(out,same[i].to,size);
            out+=size;
            in+=strlen(same[i].from);
        } else if (!strncmp(in,"\xE0\xA7",2) && (unsigned char)in[2]>=0xA6 && (unsigned char)in[2]<=0xAF) {
            *out++=(char)('0'+(unsigned char)in[2]-0xA6);
            in+=3;
        } else if ((unsigned char)*in==0xC3 && (unsigned char)in[1]>=0x80 && (unsigned char)in[1]<=0x9E &&
                   (unsigned char)in[1]!=0x97) {
            *out++=*in++;
            *out++=(char)(*in+++0x20);
        } else {
            *out++=*in>='A' && *in<='Z' ? (char)(*in+32) : *in;
            in++;
        }
    }
    *out=0;
}

/* A whole address, or a part that has a separator. "0170" stays a phone. */
static bool address(const char *text,char out[13])
{
    size_t count=0;
    bool parted=false;
    for (;*text;text++) {
        if (*text==':' || *text=='-') { parted=true; continue; }
        if (!strchr("0123456789abcdef",*text) || count==12) return false;
        out[count++]=*text>='a' ? (char)(*text-32) : *text;
    }
    out[count]=0;
    return count==12 || (parted && count>1);
}

/* The digits of a phone number. Empty if the search text holds anything else. */
static void digits(const char *in,char *out,bool search)
{
    char *start=out;
    for (;*in;in++) {
        if (*in>='0' && *in<='9') *out++=*in;
        else if (search && !strchr(" +().-",*in)) { out=start; break; }
    }
    *out=0;
}

static bool matches(sqlite3_stmt *q,const char *want,const char *number)
{
    const char *name=(const char *)sqlite3_column_text(q,1),*phone=(const char *)sqlite3_column_text(q,2);
    char line[256],plain[2*sizeof line];
    long long id=sqlite3_column_int64(q,0);
    int size=snprintf(line,sizeof line,"%s #%lld KH-%03lld %s",name ? name : "",id,id,phone ? phone : "");
    if (size<0 || (size_t)size>=sizeof line) return false;
    fold(line,plain);
    if (strstr(plain,want)) return true;
    /* KH-1 names the customer KH-001. */
    if (!strncmp(want,"kh-",3) && want[3]) {
        const char *rest=want+3;
        size_t size=strspn(rest,"0123456789");
        while (*rest=='0' && size>1) rest++,size--;
        char own[24];
        snprintf(own,sizeof own,"%lld",id);
        if (!rest[size] && !strcmp(rest,own)) return true;
    }
    if (!*number || !phone) return false;
    /* 01711123456 also finds +880 1711-123 456, and the other way round. */
    fold(phone,plain);
    digits(plain,line,false);
    return strstr(line,number) || (!strncmp(number,"8801",4) && strstr(line,number+2));
}

size_t find_request(Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,
                    unsigned char *out,int64_t now,int today)
{
    out[0]=4;
    if (n<75 || n>75+FIND_TEXT) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    uint64_t after=0;
    for (int i=0;i<8;i++) after=after<<8|in[66+i];
    int state=in[74];
    char text[FIND_TEXT+1]={0},want[2*sizeof text],number[2*sizeof text],mac[13];
    memcpy(text,in+75,n-75);
    if (after>INT64_MAX || state>FIND_ATTENTION || strlen(text)!=n-75) return 1;
    fold(text,want);
    digits(want,number,true);
    bool device=address(want,mac);
    memset(out,0,FIND_REPLY);
    /* The last receipt holds the account of today, as in the overview. */
    sqlite3_stmt *q=NULL;
    int step=sqlite3_prepare_v2(db,"SELECT c.id,c.name,c.phone,?2 IS NOT NULL AND EXISTS("
            "SELECT 1 FROM device d WHERE d.owner=c.id AND d.mac IS NOT NULL AND instr(d.mac,?2)),"
            "l.until_day,l.anchor,l.grace,l.fee,l.credit,l.blocked,l.forced "
            "FROM customer c LEFT JOIN ledger l ON l.id=c.id AND l.rev="
            "(SELECT max(last.rev) FROM ledger last WHERE last.id=c.id) "
            "WHERE c.retired=0 AND c.id>?1 ORDER BY c.id",-1,&q,NULL) ||
        sqlite3_bind_int64(q,1,(sqlite3_int64)after) ||
        (device && sqlite3_bind_text(q,2,mac,-1,SQLITE_STATIC)) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        if (*want && !sqlite3_column_int(q,3) && !matches(q,want,number)) continue;
        if (state) {
            Plan p={sqlite3_column_int(q,4),sqlite3_column_int(q,5),sqlite3_column_int(q,6),
                    sqlite3_column_int64(q,7),sqlite3_column_int64(q,8),
                    sqlite3_column_int(q,9),sqlite3_column_int(q,10)};
            enum State is=billing_state(&p,today);
            if (state==FIND_ATTENTION ? is!=GRACE && is!=EXPIRED : is!=(enum State)state) continue;
        }
        if (out[1]==FIND_PAGE) { out[2]=1; step=SQLITE_DONE; break; }
        uint64_t id=(uint64_t)sqlite3_column_int64(q,0);
        unsigned char *row=out+3+8*out[1]++;
        for (int i=8;i--;id>>=8) row[i]=(unsigned char)id;
    }
    /* A locked store is not a broken one. Ask the page to try again. */
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) { out[0]=4; return 1; }
    return FIND_REPLY;
}

size_t names_request(Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,
                     unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n!=74) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    uint64_t after=0;
    for (int i=0;i<8;i++) after=after<<8|in[66+i];
    if (after>INT64_MAX) return 1;
    memset(out,0,NAMES_REPLY);
    sqlite3_stmt *q=NULL;
    int step=sqlite3_prepare_v2(db,"SELECT c.id,c.name FROM customer c WHERE c.id>? AND EXISTS("
            "SELECT 1 FROM device d WHERE d.owner=c.id AND d.mac IS NOT NULL) ORDER BY c.id",-1,&q,NULL) ||
        sqlite3_bind_int64(q,1,(sqlite3_int64)after) ? SQLITE_ERROR : SQLITE_ROW;
    size_t used=2;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        const void *name=sqlite3_column_text(q,1);
        int size=sqlite3_column_bytes(q,1);
        if (!name || size>UINT8_MAX) { step=SQLITE_ERROR; break; }
        if (used+9+(size_t)size>NAMES_REPLY) { out[1]=1; step=SQLITE_DONE; break; }
        uint64_t id=(uint64_t)sqlite3_column_int64(q,0);
        for (int i=8;i--;id>>=8) out[used+(size_t)i]=(unsigned char)id;
        out[used+8]=(unsigned char)size;
        memcpy(out+used+9,name,(size_t)size);
        used+=9+(size_t)size;
    }
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) { out[0]=4; return 1; }
    return NAMES_REPLY;
}
