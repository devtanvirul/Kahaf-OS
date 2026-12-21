#define _GNU_SOURCE
#include "../../policy/source.h"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>

static void write_file(const char *name,const char *value)
{
    FILE *f=fopen(name,"w");
    assert(f && fputs(value,f)>=0 && fclose(f)==0);
}

int main(void)
{
    char dir[]="/tmp/kahaf-src-XXXXXX";
    assert(mkdtemp(dir) && chdir(dir)==0);
    LeaseSource s;
    write_file("leases.1","one\n");
    FILE *f=source_open(&s,1);
    assert(f);
    while (fgetc(f)!=EOF) {}
    assert(source_finish(&s));
    assert(source_open(&s,1) && !source_finish(&s));
    f=source_open(&s,1);
    assert(f && fgetc(f)=='o');
    write_file("leases.1","short\n");
    while (fgetc(f)!=EOF) {}
    assert(!source_finish(&s));
    f=source_open(&s,1);
    assert(f);
    while (fgetc(f)!=EOF) {}
    write_file("leases.2","short\n");
    assert(!rename("leases.2","leases.1") && !source_finish(&s));
    assert(!symlink("leases.1","leases.2") && !source_open(&s,2));
    assert(!chmod("leases.1",0666) && !source_open(&s,1));
    assert(!source_process(getpid(),1));
    assert(!unlink("leases.1") && !unlink("leases.2") && !chdir("/") && !rmdir(dir));
    puts("PASS complete read, concurrent rewrite, replacement, symlink and unsafe permissions");
}
