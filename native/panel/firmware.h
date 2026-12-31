/* Included by adapter.c only. A new firmware: "01" and the password opens the
 * way for one file, "03" lets the root helper test it, "04" and its SHA-256
 * writes it, "05" drops it, "00" asks how things stand. */
#include <fcntl.h>

static int firmware_request(FILE *out,const char *cookie,const char *csrf,char *body,size_t len)
{
    enum { REPLY=39 };
    uint8_t packet[66+257]={1,105},reply[REPLY+1];
    size_t size=len/2;
    if (!len || len>514 || len%2 || memchr(body,0,len)) return error_reply(out,400);
    body[len]=0;
    if (strncmp(cookie,COOKIE,strlen(COOKIE)) || !unhex(cookie+strlen(COOKIE),packet+2,32) ||
        !unhex(csrf,packet+34,32)) return error_reply(out,403);
    /* 2 is for panel_upload, never for a page. */
    if (!unhex(body,packet+66,size) || packet[66]==2) return error_reply(out,400);
    ssize_t n=exchange_size(packet,66+size,reply,sizeof reply);
    explicit_bzero(packet,sizeof packet);
    if (n<1 || (reply[0] ? n!=1 : n!=REPLY)) return error_reply(out,503);
    if (reply[0]==2) {
        /* A wrong password here does not end the session. */
        headers(out,403,NULL,-1);
        fputs("{}",out);
        return 0;
    }
    if (reply[0]) return refused(out,reply[0]);
    headers(out,200,NULL,0);
    fputs("{\"frame\":\"",out);
    for (ssize_t i=1;i<n;i++) fprintf(out,"%02x",reply[i]);
    fputs("\"}",out);
    return 0;
}

/* The file itself. It goes into the private runtime directory, which is memory,
 * and only after the writer has seen the password for it. Returns its
 * descriptor or -1. */
int panel_upload(const char *cookie,const char *csrf)
{
    uint8_t packet[67]={1,105},reply[40];
    if (strncmp(cookie,COOKIE,strlen(COOKIE)) || !unhex(cookie+strlen(COOKIE),packet+2,32) ||
        !unhex(csrf,packet+34,32)) return -1;
    packet[66]=2;
    ssize_t n=exchange_size(packet,sizeof packet,reply,sizeof reply);
    if (n!=39 || reply[0]) return -1;
    unlink(PANEL_UPLOAD);
    return open(PANEL_UPLOAD,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
}

void panel_upload_drop(void) { unlink(PANEL_UPLOAD); }
