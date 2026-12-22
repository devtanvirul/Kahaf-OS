/* Dedicated test listener. Only the mode worker may receive these records. */
int panel_request(FILE *out,const char *route,const char *cookie,
                  const char *csrf,char *body,size_t len)
{
    if (!len || len>BODY_LIMIT || memchr(body,0,len)) return error_reply(out,400);
    body[len]=0;
    unsigned op=!strcmp(route,"/api/login") ? 1 : !strcmp(route,"/api/mode") ? 2 :
                !strcmp(route,"/api/change") ? 3 : !strcmp(route,"/api/logout") ? 4 : 0;
    if (!op) return error_reply(out,400);
    uint8_t packet[BODY_LIMIT+2]={1,(uint8_t)op},reply[212];
    size_t bytes=66;
    if (op==1) {
        if (len<12) return error_reply(out,403);
        memcpy(packet+2,body,len);
        bytes=len+2;
    } else {
        if (strncmp(cookie,COOKIE,strlen(COOKIE)) ||
            !unhex(cookie+strlen(COOKIE),packet+2,32) ||
            !unhex(csrf,packet+34,32)) return error_reply(out,403);
        if (op==3) {
            if (len<3 || body[len-2]!=',' || (body[len-1]!='0' && body[len-1]!='1'))
                return error_reply(out,400);
            body[len-2]=0;
            if (!field(body,packet+66,0)) return error_reply(out,400);
            packet[74]=(uint8_t)(body[len-1]-'0');
            bytes=75;
        } else if (strcmp(body,"-")) return error_reply(out,400);
    }
    ssize_t n=exchange(packet,bytes,reply);
    if (n==1 && reply[0]==1) return error_reply(out,403);
    if (op==3 && n==1 && (reply[0]==2 || reply[0]==3)) {
        headers(out,200,NULL,0);
        fprintf(out,"{\"result\":\"%s\"}",reply[0]==2?"stale":"restored");
        return 0;
    }
    if (n!=(op==1?65:op==2?10:1) || reply[0] ||
        (op==2 && (reply[1]>=128 || reply[9]>1))) return error_reply(out,503);
    headers(out,200,op==1?reply+1:NULL,op==4);
    if (op==1) {
        fprintf(out,"{\"csrf\":\"");
        for (int i=33;i<65;i++) fprintf(out,"%02x",reply[i]);
        fprintf(out,"\"}");
    } else if (op==2) {
        fprintf(out,"{\"revision\":\"%" PRIu64 "\",\"mode\":%u}",value(reply+1),reply[9]);
    } else fprintf(out,"{}");
    return 0;
}
