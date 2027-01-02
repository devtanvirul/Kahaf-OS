#define _GNU_SOURCE
#include "http.h"
#include "look.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* What systems ask, from the makers' documentation and many phones. Android
 * and its variants use the first path on hosts of their own. */
static bool probe(const char *site,const char *path)
{
    static const char *const paths[]={"/generate_204","/gen_204","/hotspot-detect.html",
        "/library/test/success.html","/connecttest.txt","/ncsi.txt"};
    static const char *const sites[]={"captive.apple.com","www.msftconnecttest.com","www.msftncsi.com"};
    size_t n=strcspn(path,"?"),host=strcspn(site,":");
    for (size_t i=0;i<sizeof paths/sizeof *paths;i++) if (strlen(paths[i])==n && !strncmp(paths[i],path,n)) return true;
    for (size_t i=0;i<sizeof sites/sizeof *sites;i++)
        if (strlen(sites[i])==host && !strncasecmp(sites[i],site,host)) return true;
    return false;
}

int http_head(char *data,size_t used,const char *host,Ask *out)
{
    *out=(Ask){.agent=""};
    char *split=memmem(data,used,"\r\n\r\n",4);
    size_t head=split ? (size_t)(split-data)+4 : used;
    if (head>HEAD_MAX || (!split && used>=HEAD_MAX)) return 431;
    for (size_t i=0;i<head;i++) {
        if (data[i]=='\r' && (i+1==used || data[i+1]=='\n')) { i++; continue; }
        if (data[i]<' ' || (unsigned char)data[i]>126) return 400;
    }
    if (!split) return 0;
    out->head=head;
    data[head-2]=0;
    char *end=strstr(data,"\r\n"),*names[48];
    const char *authority=NULL,*origin=NULL,*type=NULL,*length=NULL,*site=NULL;
    bool odd=false;
    if (!end) return 400;
    *end=0;
    size_t count=0;
    for (char *s=end+2;*s;s=end+2) {
        end=strstr(s,"\r\n");
        char *colon=strchr(s,':');
        if (!end || !colon || colon==s || colon>end || count==48) return 400;
        *end=*colon=0;
        if (strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=strlen(s))
            return 400;
        for (size_t i=0;i<count;i++) if (!strcasecmp(names[i],s)) return 400;
        names[count++]=s;
        const char *v=colon+1+strspn(colon+1," ");
        if (!strcasecmp(s,"Host")) authority=v;
        else if (!strcasecmp(s,"Origin")) origin=v;
        else if (!strcasecmp(s,"Content-Type")) type=v;
        else if (!strcasecmp(s,"Content-Length")) length=v;
        else if (!strcasecmp(s,"Sec-Fetch-Site")) site=v;
        else if (!strcasecmp(s,"User-Agent")) out->agent=v;
        else if (!strcasecmp(s,"Accept")) out->browser=strstr(v,"application/xhtml+xml");
        else if (!strcasecmp(s,"Transfer-Encoding") || !strcasecmp(s,"Content-Encoding") ||
                 !strcasecmp(s,"Expect") || !strcasecmp(s,"Upgrade") ||
                 !strcasecmp(s,"Authorization") || !strcasecmp(s,"Forwarded") ||
                 !strncasecmp(s,"X-Forwarded-",12) || !strcasecmp(s,"X-Real-IP")) odd=true;
    }
    if (!authority) return 400;
    /* Access enforcement sends web requests of blocked devices here, whatever
     * site they were for. Only point to the notice page, and show nothing.
     * iPhones ask with HTTP/1.0 when they join a network, and may follow with it.
     * The caller sends a device that has internet to the site itself. */
    if (strcmp(authority,host)) {
        size_t line=strlen(data),tail=strlen(" HTTP/1.1");
        char *protocol=line>=tail ? data+line-tail : data+line,*path=strchr(data,' ');
        if (!*authority || !path || path[1]!='/' || path>=protocol ||
            (strcmp(protocol," HTTP/1.1") && strcmp(protocol," HTTP/1.0"))) return 400;
        *protocol=0;
        out->site=authority;
        out->path=path+1;
        bool get=!strncmp(data,"GET /",5);
        if (odd || length || head!=used || (!get && strncmp(data,"HEAD /",6))) return 400;
        out->check=probe(authority,out->path);
        return get ? 302 : 400;
    }
    if (odd) return 400;
    static const char *const pages[]={"/","/bill","/done","/guest","/welcome","/paid","/sent"};
    size_t get=strncmp(data,"GET ",4) ? 0 : 4+strcspn(data+4," ");
    for (int i=0;get && i<7;i++) {
        if (strlen(pages[i])!=get-4 || strncmp(pages[i],data+4,get-4) ||
            (strcmp(data+get," HTTP/1.1") && strcmp(data+get," HTTP/1.0"))) continue;
        out->route=(enum Route)i;
        return length || head!=used ? 400 : 200;
    }
    for (int i=0;get && i<LOOKS;i++) {
        if (strlen(look_files[i].path)!=get-4 || strncmp(look_files[i].path,data+4,get-4) || strcmp(data+get," HTTP/1.1")) continue;
        out->route=PICTURE;
        out->file=i;
        return length || head!=used ? 400 : 200;
    }
    bool ack=!strcmp(data,"POST /ack HTTP/1.1");
    bool tell=!strcmp(data,"POST /paid HTTP/1.1");
    if (ack || tell || !strcmp(data,"POST /guest HTTP/1.1")) {
        if (!length || !*length || strlen(length)>3 || *length=='0' || strspn(length,"0123456789")!=strlen(length)) return 400;
        size_t body=(size_t)atoi(length);
        if ((ack ? body!=ACK_BYTES : body>(tell ? FORM_BYTES : BODY_BYTES)) || used>head+body) return 400;
        /* The browser must state that our own page sent the form. */
        if (!origin || strncmp(origin,"http://",7) || strcmp(origin+7,host) ||
            (site && strcmp(site,"same-origin")) ||
            !type || strcmp(type,"application/x-www-form-urlencoded")) return 403;
        out->route=ack ? ACK : tell ? TELL : JOIN;
        out->body=body;
        return 200;
    }
    size_t n=strcspn(data," ");
    bool known=!strncmp(data+n," / ",3) || !strncmp(data+n," /ack ",6) || !strncmp(data+n," /bill ",7) ||
        !strncmp(data+n," /done ",7) || !strncmp(data+n," /guest ",8) || !strncmp(data+n," /welcome ",10) ||
        !strncmp(data+n," /paid ",7) || !strncmp(data+n," /sent ",7);
    return known ? 405 : 404;
}
