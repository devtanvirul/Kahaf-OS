#define _GNU_SOURCE
#include "drive_state.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

bool drive_state_read(DriveState *out)
{
    char text[160]={0};
    long long tried,last,size;
    DriveState s={0};
    int fd=open(DRIVE_STATE_FILE,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    bool ok=fd>=0 && read(fd,text,sizeof text-1)>0 && sscanf(text,"%d %d %d %lld %lld %lld",&s.on,&s.busy,&s.trouble,&tried,&last,&size)==6 &&
        s.trouble>=0 && s.trouble<256 && tried>=0 && last>=0 && size>=0;
    if (fd>=0) close(fd);
    memset(out,0,sizeof *out);
    if (!ok) return false;
    *out=s;
    out->tried=tried;
    out->last=last;
    out->size=size;
    return true;
}
