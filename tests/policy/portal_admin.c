#include "../../native/credentials.h"
#include <unistd.h>
int main(int argc,char **argv)
{
    if (argc!=2 || !geteuid() || !getegid()) return 1;
    int dir=state_lock(argv[1]);
    if (dir<0) return 1;
    int rc=provision(dir,"init") ? 0 : 1;
    close(dir);
    return rc;
}
