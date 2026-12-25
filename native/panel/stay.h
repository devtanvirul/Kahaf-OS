/* Included by adapter.c only. A device that stays signed in holds a cookie that
 * no script can read. "stay" gives it out ("01", needs a session) or deletes
 * it ("00"), "resume" opens a new session with it and renews it. */
#include <stdbool.h>

static const char *stay_cookie(const char *cookies)
{
    for (const char *p=cookies;(p=strstr(p,STAY_COOKIE));p++)
        if (p==cookies || p[-1]==' ') return p+strlen(STAY_COOKIE);
    return NULL;
}

static int stay_request(FILE *out,bool resume,const char *cookie,const char *csrf,const char *body,size_t len)
{
    enum { STAY=56, TICKET=64, MONTH=30*86400 };
    uint8_t packet[67]={1,resume ? 75 : 74},reply[1+TICKET+STAY+1];
    size_t bytes=2+STAY;
    bool drop=!resume && len==2 && !memcmp(body,"00",2);
    if (len!=2 || (memcmp(body,"01",2) && !drop)) return error_reply(out,400);
    if (resume) {
        char text[2*STAY+1]="";
        const char *value=stay_cookie(cookie);
        size_t size=value ? strcspn(value,"; ") : 0;
        if (size==sizeof text-1) memcpy(text,value,size);
        if (!unhex(text,packet+2,STAY)) return error_reply(out,403);
    } else if (!drop) {
        if (strncmp(cookie,COOKIE,strlen(COOKIE)) || !unhex(cookie+strlen(COOKIE),packet+2,32) ||
            !unhex(csrf,packet+34,32)) return error_reply(out,403);
        packet[66]=1;
        bytes=67;
    }
    const ssize_t whole=resume ? 1+TICKET+STAY : 1+STAY;
    if (!drop) {
        ssize_t n=exchange_size(packet,bytes,reply,sizeof reply);
        if (n<1 || (reply[0] ? n!=1 : n!=whole)) return error_reply(out,503);
        if (reply[0]) return refused(out,reply[0]);
    }
    fprintf(out,"HTTP/1.1 200 OK\r\n" SECURITY "Content-Type: application/json; charset=utf-8\r\n");
    if (resume) {
        fprintf(out,"Set-Cookie: " COOKIE);
        for (int i=1;i<33;i++) fprintf(out,"%02x",reply[i]);
        fprintf(out,SEAL);
    }
    fprintf(out,"Set-Cookie: " STAY_COOKIE);
    if (!drop) for (ssize_t i=whole-STAY;i<whole;i++) fprintf(out,"%02x",reply[i]);
    fprintf(out,"; Max-Age=%d" STAY_SEAL "\r\n",drop ? 0 : MONTH);
    if (resume) {
        fprintf(out,"{\"csrf\":\"");
        for (int i=33;i<65;i++) fprintf(out,"%02x",reply[i]);
        fprintf(out,"\"}");
    } else fprintf(out,"{}");
    return 0;
}
