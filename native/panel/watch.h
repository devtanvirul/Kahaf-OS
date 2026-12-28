/* Included by adapter.c only. "watch" gives the app of the owner a key that only
 * reads counts ("01", needs a session). "alerts" answers whoever holds such a
 * key, 112 hex digits in the body. No cookie is read, set or renewed by it, so
 * the app never takes the session from another device. See policy/watch.h. */
static int watch_request(FILE *out,bool ask,const char *cookie,const char *csrf,const char *body,size_t len)
{
    enum { KEY=56, HEAD=22, MARKS=32, WHOLE=HEAD+4*MARKS };
    uint8_t packet[67]={1,ask ? 81 : 80},reply[WHOLE+1];
    size_t bytes=2+KEY;
    if (ask) {
        char text[2*KEY+1]="";
        if (len!=2*KEY) return error_reply(out,400);
        memcpy(text,body,len);
        if (!unhex(text,packet+2,KEY)) return error_reply(out,400);
    } else {
        if (len!=2 || memcmp(body,"01",2)) return error_reply(out,400);
        if (strncmp(cookie,COOKIE,strlen(COOKIE)) || !unhex(cookie+strlen(COOKIE),packet+2,32) ||
            !unhex(csrf,packet+34,32)) return error_reply(out,403);
        packet[66]=1;
        bytes=67;
    }
    ssize_t n=exchange_size(packet,bytes,reply,sizeof reply);
    if (n<1 || (reply[0] ? n!=1 : n!=(ask ? WHOLE : 1+KEY))) return error_reply(out,503);
    if (reply[0]) return refused(out,reply[0]);
    if (ask && (reply[13]>4 || reply[14]>1 || reply[15]>MARKS)) return error_reply(out,503);
    /* Without a statement about the session, as "-1" leaves every cookie alone. */
    headers(out,200,NULL,-1);
    if (!ask) {
        fprintf(out,"{\"key\":\"");
        for (int i=1;i<=KEY;i++) fprintf(out,"%02x",reply[i]);
        fprintf(out,"\"}");
        return 0;
    }
    const char *names[]={"expired","grace","expiredNew","graceNew"};
    fprintf(out,"{\"day\":%u",small(reply+1,4));
    for (int i=0;i<4;i++) fprintf(out,",\"%s\":%u",names[i],small(reply+5+2*i,2));
    fprintf(out,",\"line\":%u,\"told\":%u,\"toldAt\":%u,\"marks\":",reply[13],small(reply+16,2),small(reply+18,4));
    if (!reply[14]) fprintf(out,"null}");
    else {
        fputc('[',out);
        for (int i=0;i<reply[15];i++)
            fprintf(out,"%s\"%02x%02x%02x%02x\"",i ? "," : "",reply[HEAD+4*i],reply[HEAD+4*i+1],reply[HEAD+4*i+2],reply[HEAD+4*i+3]);
        fprintf(out,"]}");
    }
    return 0;
}
