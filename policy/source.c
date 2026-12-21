#define _GNU_SOURCE
#include "source.h"
#include <fcntl.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

FILE *source_open(LeaseSource *src,uint64_t generation)
{
    *src=(LeaseSource){0};
    snprintf(src->name,sizeof src->name,"leases.%" PRIu64,generation);
    int fd=open(src->name,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return NULL;
    struct stat *s=&src->before;
    if (!fstat(fd,s) && S_ISREG(s->st_mode) && s->st_nlink==1 &&
        s->st_uid==geteuid() && !(s->st_mode&0022)) {
        src->file=fdopen(fd,"r");
        if (src->file) return src->file;
    }
    close(fd);
    return NULL;
}

static bool same(const struct stat *a,const struct stat *b)
{
    return a->st_dev==b->st_dev && a->st_ino==b->st_ino && a->st_size==b->st_size &&
           a->st_mtim.tv_sec==b->st_mtim.tv_sec && a->st_mtim.tv_nsec==b->st_mtim.tv_nsec &&
           a->st_ctim.tv_sec==b->st_ctim.tv_sec && a->st_ctim.tv_nsec==b->st_ctim.tv_nsec;
}

bool source_finish(LeaseSource *src)
{
    if (!src->file) return false;
    struct stat fd,path;
    bool stable=feof(src->file) && !ferror(src->file) &&
        !fstat(fileno(src->file),&fd) && same(&src->before,&fd) &&
        !lstat(src->name,&path) && same(&fd,&path);
    int rc=fclose(src->file);
    src->file=NULL;
    return stable && !rc;
}

bool source_process(uint32_t pid,uint64_t started)
{
    if (pid<2 || pid>INT32_MAX || !started) return false;
    char path[64],line[1024];
    snprintf(path,sizeof path,"/proc/%u/stat",pid);
    FILE *f=fopen(path,"r");
    if (!f) return false;
    bool ok=fgets(line,sizeof line,f)!=NULL;
    fclose(f);
    if (!ok) return false;
    char *name=strchr(line,'('), *end=strrchr(line,')');
    if (!name || !end || end-name!=8 || strncmp(name,"(dnsmasq) ",10)) return false;
    char *save=NULL;
    char *word=strtok_r(end+1," ",&save);
    if (!word || *word=='Z' || *word=='X') return false;
    for (int field=4;field<=22;field++) {
        word=strtok_r(NULL," ",&save);
        if (!word) return false;
    }
    char *tail;
    return strtoull(word,&tail,10)==started && *tail==0;
}
