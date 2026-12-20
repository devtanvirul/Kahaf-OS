#define _GNU_SOURCE
#include "enroll.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static const char code[]="57a10d98d123b416de897231beb4aa43";

static int open_gate(Enrollment *gate,const char *mode,const char *value)
{
    int fd[2];
    assert(pipe(fd)==0);
    assert(write(fd[1],value,strlen(value))==(ssize_t)strlen(value));
    close(fd[1]);
    assert(dup2(fd[0],0)==0);
    close(fd[0]);
    clearerr(stdin);
    return enrollment_open(gate,mode);
}

static int attempt(Enrollment *g,const char *claim)
{
    char password[]="disposable-lab-password";
    return enrollment_submit(g,claim,password,strlen(password));
}

static void race(Enrollment *g,int expected)
{
    int start[2], winners=0;
    assert(pipe(start)==0);
    for (int i=0;i<6;i++) {
        pid_t child=fork();
        assert(child>=0);
        if (!child) {
            close(start[1]);
            char b;
            assert(read(start[0],&b,1)==1);
            int rc=attempt(g,code);
            _exit(rc==expected ? 0 : rc==410 ? 1 : 2);
        }
    }
    close(start[0]);
    assert(write(start[1],"123456",6)==6);
    close(start[1]);
    for (int i=0;i<6;i++) {
        int status;
        assert(wait(&status)>0 && WIFEXITED(status) && WEXITSTATUS(status)<=1);
        if (!WEXITSTATUS(status)) winners++;
    }
    assert(winners==1 && attempt(g,code)==410);
}

int main(int argc,char **argv)
{
    (void)argv;
    Enrollment *g=mmap(NULL,sizeof *g,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
    assert(g!=MAP_FAILED);
    assert(!open_gate(g,"recover",code));
    assert(!open_gate(g,"setup","short"));
    assert(!open_gate(g,"setup","0000000000000000000000000000000x"));
    assert(open_gate(g,"setup",code));
    char bad[]="short";
    assert(enrollment_submit(g,code,bad,5)==400);
    assert(enrollment_status(g)==5);
    g->deadline=0;
    assert(attempt(g,code)==410 && enrollment_status(g)==ABORTED);
    assert(open_gate(g,"setup",code));
    for (int i=4;i>0;i--) {
        assert(attempt(g,"wrong")==403);
        assert(enrollment_status(g)==i);
    }
    assert(attempt(g,"wrong")==410 && attempt(g,code)==410);
    assert(open_gate(g,"setup",code));
    if (argc>1) {
        /* Missing executable must consume the grant without reporting success. */
        race(g,409);
        assert(enrollment_status(g)==ABORTED);
    } else {
        race(g,201);
        assert(enrollment_status(g)==COMPLETE);
        assert(!open_gate(g,"setup",code));
        assert(open_gate(g,"recover",code));
        race(g,201);
        assert(enrollment_status(g)==COMPLETE);
    }
    munmap(g,sizeof *g);
    puts("PASS native enrollment expiry, attempt limit, concurrent claim and replay rejection");
}
