#define _GNU_SOURCE
#include "lookup.h"
#include "tool.h"
#include <stdio.h>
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

/* The logical interfaces on the customer device. */
int zones(char out[ZONES][64])
{
    char customer[64],management[64],device[64],section[64],text[2048];
    int n=0;
    get("kahaf.main.customer",customer);
    get("kahaf.main.management",management);
    if (!customer[0] || !management[0] || !strcmp(customer,management)) return 0;
    for (int i=0;i<SECTIONS && n<ZONES && show("network","interface",i,text,sizeof text,section);i++)
        if (option(text,"network",section,"device",device,sizeof device) && !strcmp(device,customer))
            snprintf(out[n++],64,"%s",section);
    return n;
}
