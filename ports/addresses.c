#define _GNU_SOURCE
/* dnsmasq keeps its list of given addresses in /tmp, so a restart of the router
 * empties it. A device behind an access point or a switch does not notice the
 * restart and uses its address for hours without asking. dnsmasq would then
 * give the same address to somebody else, and both lose the internet again and
 * again. So a copy goes to flash, and kahaf-addresses.init puts it back before
 * dnsmasq starts. Few writes: at most one in five minutes, and only after a
 * change or three hours. */
#include "addresses.h"
#include "../traffic/nft.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char text[65536],kept[65536];

static bool same(const struct stat *a,const struct stat *b)
{
    return a->st_size==b->st_size && a->st_mtim.tv_sec==b->st_mtim.tv_sec && a->st_mtim.tv_nsec==b->st_mtim.tv_nsec;
}

static size_t load(const char *path,struct stat *st)
{
    struct stat after;
    size_t used=0;
    ssize_t n=0;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return 0;
    if (!fstat(fd,st) && S_ISREG(st->st_mode) && st->st_size<(off_t)sizeof text)
        while ((n=read(fd,text+used,sizeof text-1-used))>0 || (n<0 && errno==EINTR)) used+=n>0 ? (size_t)n : 0;
    if (n || fstat(fd,&after) || !same(st,&after) || (off_t)used!=st->st_size || !used || text[used-1]!='\n') used=0;
    close(fd);
    text[used]=0;
    return used;
}

/* end MAC address name client, as dnsmasq writes it */
static bool row(const char *line,uint64_t *digest)
{
    char end[21],mac[18],address[16],plain[40];
    int at=0;
    struct in_addr a;
    if (sscanf(line,"%20[0-9] %17[0-9a-fA-F:] %15[0-9.] %n",end,mac,address,&at)!=3 || !at || !strchr(line+at,' ') ||
        strlen(mac)!=17 || inet_pton(AF_INET,address,&a)!=1) return false;
    for (int i=0;i<17;i++) if ((i%3==2)!=(mac[i]==':')) return false;
    for (const char *p=line;*p;p++) if (*p<' ' || *p>'~') return false;
    snprintf(plain,sizeof plain,"%s %s",mac,address);
    *digest+=nft_digest(plain);
    return true;
}

static bool save(const char *state,size_t size)
{
    char name[128],temp[128];
    int n=snprintf(name,sizeof name,"%s/" ADDRESSES_NAME,state),m=snprintf(temp,sizeof temp,"%s/" ADDRESSES_NAME ".new",state);
    if (n<0 || m<0 || n>=(int)sizeof name || m>=(int)sizeof temp) return false;
    int fd=open(temp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    bool ok=write(fd,kept,size)==(ssize_t)size && !fsync(fd);
    if (close(fd)) ok=false;
    if (ok && !rename(temp,name)) return true;
    unlink(temp);
    return false;
}

void addresses_keep(Addressbook *book,const char *leases,const char *state,int64_t now,bool last)
{
    struct stat st;
    if (!last && book->at && now-book->at<ADDRESSES_PAUSE) return;
    bool old=!book->at || now-book->at>=ADDRESSES_AGE;
    if (stat(leases,&st)) return;
    if (!old && st.st_mtim.tv_sec==book->seen.tv_sec && st.st_mtim.tv_nsec==book->seen.tv_nsec) return;
    if (!load(leases,&st)) return;
    size_t size=0;
    uint64_t devices=0;
    for (char *line=text,*next;*line;line=next) {
        next=strchr(line,'\n');
        *next++=0;
        if (!strncmp(line,"duid ",5)) break; /* DHCPv6 rows follow. */
        if (!row(line,&devices)) continue;
        size_t n=strlen(line);
        memcpy(kept+size,line,n);
        size+=n;
        kept[size++]='\n';
    }
    /* An empty list says nothing about devices that are still there. */
    if (!size || (!old && !last && devices==book->devices)) return;
    book->at=now;
    if (!save(state,size)) return;
    book->devices=devices;
    book->seen=st.st_mtim;
}
