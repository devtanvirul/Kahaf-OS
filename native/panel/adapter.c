/* Private, one-shot CGI. Only a trusted loopback TLS server may supply the
 * environment. Never install in a shared web root or run as root. */
#define _GNU_SOURCE
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#ifndef RUNTIME
#define RUNTIME "/var/run/kahaf-admin"
#endif
#define CONTROL RUNTIME "/control.sock"
#define COOKIE "__Host-kahaf="
#define SEAL "; Path=/; Secure; HttpOnly; SameSite=Strict\r\n"

static const char *env(const char *key)
{
    const char *v=getenv(key);
    return v ? v : "";
}

static void headers(int status, const uint8_t *session,int logout)
{
    const char *reason=status==200?"OK":status==400?"Bad Request":
        status==403?"Forbidden":status==429?"Too Many Requests":"Service Unavailable";
    printf("Status: %d %s\r\nContent-Type: application/json; charset=utf-8\r\n"
           "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n",status,reason);
    if (session) {
        printf("Set-Cookie: " COOKIE);
        for (int i=0;i<32;i++) printf("%02x",session[i]);
        printf(SEAL);
    } else if (status==403 || status==503 || logout) {
        printf("Set-Cookie: " COOKIE "; Max-Age=0" SEAL);
    }
    printf("\r\n");
}

static int error_reply(int status)
{
    headers(status,NULL,0);
    printf("{}");
    return 0;
}

static int number(const char *s,uint64_t *out)
{
    size_t n=strlen(s);
    if (!n || n>19 || (n>1 && *s=='0') || strspn(s,"0123456789")!=n) return 0;
    *out=strtoull(s,NULL,10);
    return *out<=INT64_MAX;
}

static int field(const char *s,uint8_t *dest,int owner)
{
    uint64_t n;
    if (!number(s,&n) || (owner && !n)) return 0;
    for (int i=7;i>=0;i--,n>>=8) dest[i]=(uint8_t)n;
    return 1;
}

static int unhex(const char *s,uint8_t *dest)
{
    const char *hex="0123456789abcdef";
    if (strlen(s)!=64) return 0;
    for (int i=0;i<32;i++) {
        const char *a=strchr(hex,s[2*i]), *b=strchr(hex,s[2*i+1]);
        if (!a || !b) return 0;
        dest[i]=(uint8_t)((a-hex)*16+(b-hex));
    }
    return 1;
}

static ssize_t exchange(const uint8_t *packet,size_t len,uint8_t *reply)
{
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=CONTROL};
    struct stat st;
    uid_t uid=geteuid();
    gid_t gid=getegid();
    if (!uid || !gid || lstat(RUNTIME,&st) || !S_ISDIR(st.st_mode) ||
        st.st_uid!=uid || (st.st_mode&0077) || lstat(CONTROL,&st) ||
        !S_ISSOCK(st.st_mode) || st.st_uid!=uid || (st.st_mode&0777)!=0600) return -1;
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    if (fd<0) return -1;
    struct ucred peer;
    socklen_t size=sizeof peer;
    ssize_t n=-1;
    if (!connect(fd,(struct sockaddr *)&addr,sizeof addr) &&
        !getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size) && size==sizeof peer &&
        peer.pid>0 && peer.uid==uid && peer.gid==gid &&
        send(fd,packet,len,MSG_NOSIGNAL)==(ssize_t)len)
        n=recv(fd,reply,212,MSG_TRUNC);
    close(fd);
    return n;
}

static uint64_t value(const uint8_t *p)
{
    uint64_t n=0;
    for (int i=0;i<8;i++) n=(n<<8)|p[i];
    return n;
}

static void string(const uint8_t *s,size_t n)
{
    putchar('"');
    for (size_t i=0;i<n && s[i];i++) {
        if (s[i]<32 || s[i]=='"' || s[i]=='\\' || s[i]=='<') printf("\\u%04x",s[i]);
        else putchar(s[i]);
    }
    putchar('"');
}

int main(void)
{
    alarm(30);
    uint64_t port,len;
    char origin[48],body[257];
    if (!number(env("SERVER_PORT"),&port) || !port || port>65535) return error_reply(403);
    strcpy(origin,"https://127.0.0.1");
    if (port!=443) snprintf(origin,sizeof origin,"https://127.0.0.1:%" PRIu64,port);
    if (strcmp(env("HTTPS"),"on") || strcmp(env("REMOTE_ADDR"),"127.0.0.1") ||
        strcmp(env("SERVER_ADDR"),"127.0.0.1") || strcmp(env("HTTP_HOST"),origin+8) ||
        strcmp(env("HTTP_ORIGIN"),origin) || strcmp(env("REQUEST_METHOD"),"POST") ||
        *env("HTTP_TRANSFER_ENCODING") || *env("QUERY_STRING")) return error_reply(403);
    if (strcmp(env("CONTENT_TYPE"),"application/octet-stream") ||
        !number(env("CONTENT_LENGTH"),&len) || !len || len>256 ||
        fread(body,1,len,stdin)!=len || memchr(body,0,len)) return error_reply(400);
    body[len]=0;
    const char *routes[]={"","/api/login","/api/logout","/api/customers","/api/devices"};
    int op=1;
    while (op<=4 && strcmp(env("REQUEST_URI"),routes[op])) op++;
    if (op>4) return error_reply(400);
    uint8_t packet[258]={1,(uint8_t)op},reply[212];
    size_t bytes=66;
    if (op==1) {
        memcpy(packet+2,body,len);
        bytes=len+2;
    } else {
        const char *cookie=env("HTTP_COOKIE");
        if (strncmp(cookie,COOKIE,strlen(COOKIE)) ||
            !unhex(cookie+strlen(COOKIE),packet+2) ||
            !unhex(env("HTTP_X_KAHAF_CSRF"),packet+34)) return error_reply(403);
        if (op==2 && strcmp(body,"-")) return error_reply(400);
        if (op==3) {
            if (!field(body,packet+66,0)) return error_reply(400);
            bytes=74;
        }
        if (op==4) {
            char *comma=strchr(body,',');
            if (!comma) return error_reply(400);
            *comma=0;
            if (!field(body,packet+66,1) || !field(comma+1,packet+74,0)) return error_reply(400);
            bytes=82;
        }
    }
    ssize_t n=exchange(packet,bytes,reply);
    const int expected[]={0,65,1,211,21};
    if (n<1 || (reply[0] ? n!=1 : n!=expected[op])) return error_reply(503);
    if (reply[0]==1 && op>=3) {
        headers(200,NULL,0);
        printf("null");
        return 0;
    }
    if (reply[0]) return error_reply(reply[0]==2?403:reply[0]==3?429:reply[0]==4?400:503);
    const uint8_t *data=reply+1;
    const char *states[]={"Invalid","Blocked","Expired","Free","Active","Grace"};
    if (op==3 && value(data+40)>=6) return error_reply(503);
    headers(200,op==1?data:NULL,op==2);
    if (op==1) {
        printf("{\"csrf\":\"");
        for (int i=32;i<64;i++) printf("%02x",data[i]);
        printf("\"}");
    } else if (op==2) printf("{}");
    else if (op==3) {
        const char *keys[]={"id","devices","cap","fee","end"};
        putchar('{');
        for (int i=0;i<5;i++) printf("\"%s\":\"%" PRIu64 "\",",keys[i],value(data+8*i));
        printf("\"state\":\"%s\",\"name\":",states[value(data+40)]);
        string(data+48,129);
        printf(",\"phone\":");
        string(data+177,33);
        putchar('}');
    } else {
        printf("{\"id\":\"%" PRIu64 "\",\"mac\":",value(data));
        string(data+8,12);
        putchar('}');
    }
    return 0;
}
