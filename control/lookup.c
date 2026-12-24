#define _GNU_SOURCE
#include "lookup.h"
#include "tool.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool word(const char *s)
{
    size_t n=strlen(s);
    return n && n<64 && strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==n;
}

/* One option from the output of uci show. False when it is missing, a list or
 * too long. */
bool option(const char *text,const char *config,const char *section,const char *name,char *out,size_t size)
{
    char prefix[160];
    int length=snprintf(prefix,sizeof prefix,"%s.%s.%s='",config,section,name);
    out[0]=0;
    for (const char *line=text;line && *line;line=strchr(line,'\n') ? strchr(line,'\n')+1 : NULL) {
        if (strncmp(line,prefix,(size_t)length)) continue;
        size_t used=0;
        for (const char *p=line+length;*p && *p!='\n' && used+1<size;) {
            if (*p!='\'') { out[used++]=*p++; continue; }
            if (p[1]=='\n' || !p[1]) { out[used]=0; return true; }
            if (strncmp(p,"'\\''",4)) break;
            out[used++]='\'';
            p+=4;
        }
        out[0]=0;
        return false;
    }
    return false;
}

/* Prints section number i of a type and finds its name. */
bool show(const char *config,const char *type,int i,char *text,size_t size,char section[64])
{
    char key[64],end[32];
    snprintf(key,sizeof key,"%s.@%s[%d]",config,type,i);
    snprintf(end,sizeof end,"=%s",type);
    char *const args[]={UCI,"-q","-X","show",key,NULL};
    if (!run(args,NULL,text,size)) return false;
    size_t skip=strlen(config)+1,n;
    char *stop=strstr(text,end);
    if (!stop || strncmp(text,config,skip-1) || text[skip-1]!='.' || (n=(size_t)(stop-text)-skip)>=64) return false;
    memcpy(section,text+skip,n);
    section[n]=0;
    return word(section);
}

/* All options of one section, or nothing. */
bool section(const char *key,char text[2048])
{
    char *const args[]={UCI,"-q","-X","show",(char *)key,NULL};
    if (run(args,NULL,text,2048)) return true;
    text[0]=0;
    return false;
}

bool equals(const char *text,const char *config,const char *name,const char *key,const char *wanted)
{
    char value[64];
    return option(text,config,name,key,value,sizeof value) && !strcmp(value,wanted);
}

bool subnet(const char *text,const char *zone,uint32_t *out,unsigned *prefix)
{
    char address[64],mask[64];
    struct in_addr a,m;
    if (!option(text,"network",zone,"ipaddr",address,sizeof address)) return false;
    char *slash=strchr(address,'/');
    if (slash) {
        *slash++=0;
        size_t n=strlen(slash);
        if (!n || n>2 || strspn(slash,"0123456789")!=n) return false;
        *prefix=(unsigned)atoi(slash);
    } else {
        if (!option(text,"network",zone,"netmask",mask,sizeof mask) || inet_pton(AF_INET,mask,&m)!=1) return false;
        uint32_t bits=ntohl(m.s_addr);
        for (*prefix=0;*prefix<32 && bits&0x80000000U;bits<<=1) ++*prefix;
        if (bits) return false;
    }
    if (*prefix>32 || inet_pton(AF_INET,address,&a)!=1) return false;
    *out=ntohl(a.s_addr);
    return true;
}

static int interfaces(char out[ZONES][64],bool home)
{
    char customer[64],management[64],device[64],section[64],text[2048];
    int n=0;
    get("kahaf.main.customer",customer);
    get("kahaf.main.management",management);
    if (!customer[0] || !management[0] || !strcmp(customer,management)) return 0;
    for (int i=0;i<SECTIONS && n<ZONES && show("network","interface",i,text,sizeof text,section);i++)
        if (option(text,"network",section,"device",device,sizeof device) && !strcmp(device,home ? management : customer))
            snprintf(out[n++],64,"%s",section);
    return n;
}

int zones(char out[ZONES][64]) { return interfaces(out,false); }
int homes(char out[ZONES][64]) { return interfaces(out,true); }
