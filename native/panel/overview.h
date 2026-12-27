/* One browser request, three private frames. Layouts are in native/status.h.
 * A value the worker could not read becomes null, never zero. */
static void status_number(FILE *out,const char *key,const uint8_t *p)
{
    uint64_t n=value(p);
    if (n>INT64_MAX) fprintf(out,"\"%s\":null",key);
    else fprintf(out,"\"%s\":\"%" PRIu64 "\"",key,n);
}

static void status_text(FILE *out,const char *key,const uint8_t *p,size_t size)
{
    fprintf(out,"\"%s\":",key);
    if (*p) string(out,p,size);
    else fputs("null",out);
}

static int status_reply(FILE *out,const char *cookie,const char *csrf,const char *body)
{
    enum { FIELDS=11, MODEL=64, RELEASE=48, ROLES=3, NAME=16, ROW=NAME+17, COUNTS=7, PORTS=8, PORT=NAME+6 };
    static const ssize_t sizes[]={1+8*FIELDS+MODEL+RELEASE,1+ROLES*ROW+PORTS*PORT,1+8*COUNTS};
    uint8_t packet[66]={1},reply[3][1+ROLES*ROW+PORTS*PORT+1];
    if (strcmp(body,"-")) return error_reply(out,400);
    if (strncmp(cookie,COOKIE,strlen(COOKIE)) ||
        !unhex(cookie+strlen(COOKIE),packet+2,32) ||
        !unhex(csrf,packet+34,32)) return error_reply(out,403);
    for (int i=0;i<3;i++) {
        packet[1]=(uint8_t)(42+i);
        ssize_t n=exchange_size(packet,sizeof packet,reply[i],sizeof reply[i]);
        if (n==1 && reply[i][0]==2) {
            /* Polling is automatic. A tab with a replaced session must not
             * delete the cookie of the newer sign-in in the same browser. */
            headers(out,403,NULL,-1);
            fputs("{}",out);
            return 0;
        }
        if (n!=sizes[i] || reply[i][0]) return error_reply(out,503);
    }
    for (int i=0;i<ROLES;i++) if (reply[1][1+i*ROW+NAME]>4) return error_reply(out,503);
    for (int i=0;i<PORTS;i++) if (reply[1][1+ROLES*ROW+i*PORT+NAME]>3) return error_reply(out,503);
    const char *system[]={"uptime","load1","load5","load15","memory","memoryFree","storage","storageFree",
                          "clock","synced","heat"};
    const char *counts[]={"total","active","grace","expired","free","blocked","devices"};
    const char *roles[]={"management","customer","wan"},*states[]={"unset","unknown","up","down","missing"};
    headers(out,200,NULL,0);
    fputs("{\"router\":{",out);
    const uint8_t *p=reply[0]+1;
    for (int i=0;i<FIELDS;i++,p+=8) {
        status_number(out,system[i],p);
        putc(',',out);
    }
    status_text(out,"model",p,MODEL);
    putc(',',out);
    status_text(out,"release",p+MODEL,RELEASE);
    if (panel_certificate>0) fprintf(out,",\"certificate\":\"%" PRId64 "\"",panel_certificate);
    else fputs(",\"certificate\":null",out);
    fputs("},\"links\":[",out);
    p=reply[1]+1;
    for (int i=0;i<ROLES;i++,p+=ROW) {
        fprintf(out,"%s{\"role\":\"%s\",\"state\":\"%s\",",i?",":"",roles[i],states[p[NAME]]);
        status_text(out,"name",p,NAME);
        putc(',',out);
        status_number(out,"received",p+NAME+1);
        putc(',',out);
        status_number(out,"sent",p+NAME+9);
        putc('}',out);
    }
    fputs("],\"ports\":[",out);
    for (int i=0;i<PORTS && *p;i++,p+=PORT) {
        static const char *socket_states[]={"off","off","empty","up"};
        const uint8_t *s=p+NAME+1;
        fprintf(out,"%s{\"state\":\"%s\",\"speed\":%u,\"half\":%s,",i?",":"",socket_states[p[NAME]],
                (unsigned)s[0]<<24|(unsigned)s[1]<<16|(unsigned)s[2]<<8|s[3],s[4]==2?"true":"false");
        status_text(out,"name",p,NAME);
        putc('}',out);
    }
    fputs("],\"customers\":{",out);
    p=reply[2]+1;
    for (int i=0;i<COUNTS;i++,p+=8) {
        if (i) putc(',',out);
        status_number(out,counts[i],p);
    }
    fputs("}}",out);
    return 0;
}
