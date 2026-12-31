/* Included by adapter.c for the packaged billing panel. Reads that would
 * otherwise cost the browser one round trip for every customer, for every three
 * days of a chart or for every eighteen balances. Each asks the writer the same questions as before,
 * one after the other, with the same session check on each. Nothing here writes. */
enum { ROWS=12, ROWS_MOST=8000, CHART_PAGES=11, DUES_PAGES=5, DUES_HEAD=14, DUES_ROW=212 };

static int session_packet(uint8_t *packet,int op,const char *cookie,const char *csrf)
{
    packet[0]=1;
    packet[1]=(uint8_t)op;
    return !strncmp(cookie,COOKIE,strlen(COOKIE)) && unhex(cookie+strlen(COOKIE),packet+2,32) && unhex(csrf,packet+34,32);
}

/* Either a customer number, for up to ROWS customers after it, or "=" and up to
 * ROWS numbers, for exactly these in this order, null for one that is gone. */
static int rows_request(FILE *out,const char *cookie,const char *csrf,char *body,size_t len)
{
    uint8_t packet[74],reply[212];
    if (!len || len>256 || memchr(body,0,len)) return error_reply(out,400);
    body[len]=0;
    if (!session_packet(packet,3,cookie,csrf)) return error_reply(out,403);
    const int chosen=*body=='=';
    uint64_t want[ROWS],after=0;
    int count=0;
    if (chosen) {
        char *list=body+1;
        for (char *part;(part=strsep(&list,","));count++)
            if (count>=ROWS || !number(part,&want[count]) || !want[count]) return error_reply(out,400);
    } else {
        if (!number(body,&after)) return error_reply(out,400);
        count=ROWS;
    }
    char *text=NULL;
    size_t size=0;
    FILE *rows=open_memstream(&text,&size);
    if (!rows) return error_reply(out,503);
    int status=0,ended=0;
    for (int i=0;i<count && !status && !ended;i++) {
        uint64_t cursor=chosen ? want[i]-1 : after;
        for (int k=7;k>=0;k--) { packet[66+k]=(uint8_t)cursor; cursor>>=8; }
        ssize_t n=exchange(packet,sizeof packet,reply);
        if (n==1 && reply[0]==1) reply[0]=0xff;
        else if (n==1 && reply[0]) { status=reply[0]; break; }
        else if (n!=211 || reply[0] || value(reply+41)>=6) { status=5; break; }
        const int none=reply[0]==0xff || (chosen && value(reply+1)!=want[i]);
        if (none && !chosen) { ended=1; break; }
        if (i) putc(',',rows);
        if (none) fputs("null",rows);
        else {
            after=value(reply+1);
            customer_row(rows,reply+1);
        }
        /* The browser continues after the last one that it got. */
        if (!chosen && ftell(rows)>ROWS_MOST-1200) break;
    }
    if (fclose(rows)) status=5;
    if (status) refused(out,(unsigned)status);
    else {
        headers(out,200,NULL,0);
        fprintf(out,"{\"rows\":[%s],\"end\":%s}",text,ended?"true":"false");
    }
    free(text);
    return 0;
}

/* The whole period of a chart, under the summary of its first part. The writer
 * refuses a later part when a new reading came in between, and so does this. */
static int chart_request(FILE *out,const char *cookie,const char *csrf,char *body,size_t len)
{
    uint8_t packet[101],reply[212];
    if (!len || len>256 || memchr(body,0,len)) return error_reply(out,400);
    body[len]=0;
    if (!session_packet(packet,0,cookie,csrf)) return error_reply(out,403);
    size_t bytes=usage_request(body,packet);
    if (bytes!=85 || packet[1]!=6) return error_reply(out,400);
    char *text=NULL;
    size_t size=0;
    FILE *rows=open_memstream(&text,&size);
    if (!rows) return error_reply(out,503);
    int status=0,more=1;
    uint8_t summary[37];
    for (int page=0;more && !status;page++) {
        ssize_t n=exchange(packet,bytes,reply);
        if (n==1 && reply[0]) status=reply[0];
        else if (n!=191 || reply[0] || page==CHART_PAGES || !usage_valid(reply) ||
                 (page && memcmp(summary,reply+19,sizeof summary))) status=5;
        else {
            memcpy(summary,reply+19,sizeof summary);
            usage_rows(rows,reply,!page);
            more=reply[2];
            memcpy(packet+85,reply+3,16);
            bytes=101;
        }
    }
    if (fclose(rows)) status=5;
    if (status) { if (status==1) error_reply(out,404); else refused(out,(unsigned)status); }
    else {
        headers(out,200,NULL,0);
        fputs("{\"summary\":",out);
        write_bucket(out,summary);
        fprintf(out,",\"rows\":[%s],\"next\":\"\"}",text);
    }
    free(text);
    return 0;
}

/* Balances of up to DUES_PAGES times eighteen accounts after the given one. Each
 * part stays as the writer sent it, without its empty rest. */
static int dues_request(FILE *out,const char *cookie,const char *csrf,char *body,size_t len)
{
    uint8_t packet[74],reply[3856];
    if (len!=16) return error_reply(out,400);
    body[len]=0;
    if (!session_packet(packet,99,cookie,csrf)) return error_reply(out,403);
    if (!unhex(body,packet+66,8)) return error_reply(out,400);
    char *text=NULL;
    size_t size=0;
    FILE *parts=open_memstream(&text,&size);
    if (!parts) return error_reply(out,503);
    int status=0,more=1;
    for (int page=0;more && !status && page<DUES_PAGES;page++) {
        ssize_t n=exchange_size(packet,sizeof packet,reply,sizeof reply);
        if (n==1 && reply[0]) { status=reply[0]; break; }
        const uint8_t *data=reply+1;
        const unsigned count=data[0];
        if (n!=3855 || reply[0] || count>18 || data[1]>1 || (data[1] && count!=18)) { status=5; break; }
        fputs(page ? ",\"" : "\"",parts);
        for (size_t i=0;i<DUES_HEAD+DUES_ROW*count;i++) fprintf(parts,"%02x",data[i]);
        putc('"',parts);
        more=data[1];
        if (more) memcpy(packet+66,data+DUES_HEAD+DUES_ROW*(count-1),8);
    }
    if (fclose(parts)) status=5;
    if (status) { if (status==1) error_reply(out,404); else refused(out,(unsigned)status); }
    else {
        headers(out,200,NULL,0);
        fprintf(out,"{\"frames\":[%s]}",text);
    }
    free(text);
    return 0;
}
