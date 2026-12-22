/* Packaged billing only. Backup parts and the clock check use hex frames of
 * their own size. Every other route keeps the small fixed buffers. */
static int transfer_request(FILE *out,const char *route,const char *cookie,
                            const char *csrf,char *body,size_t len)
{
    enum { SEALED=4112 };
    /* Payload bounds after the ticket, and the exact success size or 0. */
    static const struct { const char *route; size_t least,most; ssize_t reply; } ops[]={
        {"/api/backup-export",2,257,57}, {"/api/backup-read",20,20,0},
        {"/api/backup-import",42,297,17}, {"/api/backup-write",21,20+SEALED,2},
        {"/api/backup-cancel",16,16,2}, {"/api/clock",0,0,10}};
    size_t i=0;
    while (i<6 && strcmp(route,ops[i].route)) i++;
    if (i==6 || !len || len>TRANSFER_LIMIT || memchr(body,0,len)) return error_reply(out,400);
    body[len]=0;
    size_t bytes=len/2;
    if (i==5) {
        if (strcmp(body,"-")) return error_reply(out,400);
        bytes=0;
    } else if (bytes<ops[i].least || bytes>ops[i].most) return error_reply(out,400);
    uint8_t packet[66+TRANSFER_LIMIT/2]={1,(uint8_t)(36+i)},reply[SEALED+2];
    if (strncmp(cookie,COOKIE,strlen(COOKIE)) ||
        !unhex(cookie+strlen(COOKIE),packet+2,32) || !unhex(csrf,packet+34,32))
        return error_reply(out,403);
    if (bytes && !unhex(body,packet+66,bytes)) return error_reply(out,400);
    ssize_t n=exchange_size(packet,66+bytes,reply,sizeof reply);
    explicit_bzero(packet,sizeof packet);
    if (n<1 || n>SEALED+1 || (reply[0] ? n!=1 : ops[i].reply ? n!=ops[i].reply : n<18))
        return error_reply(out,503);
    if (reply[0]==1) return error_reply(out,404);
    if (reply[0]) return refused(out,reply[0]);
    headers(out,200,NULL,0);
    fputs("{\"frame\":\"",out);
    for (ssize_t k=1;k<n;k++) fprintf(out,"%02x",reply[k]);
    fputs("\"}",out);
    return 0;
}
