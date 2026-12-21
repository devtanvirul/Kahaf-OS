#include "../../policy/usage.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

static void regression(void)
{
    Usage s={0};
#define RECORD(c,e,n,u,d) usage_record(&s,(UsageSample){c,e,n,u,d})
    assert(RECORD(0,1,1,1,1)==USAGE_INVALID);
    assert(RECORD(2,1,1,10,50)==USAGE_OK);
    assert(RECORD(2,1,1,10,50)==USAGE_REPEAT);
    assert(RECORD(2,1,1,10,51)==USAGE_INVALID);
    assert(RECORD(5,1,2,99,99)==USAGE_INVALID);
    assert(RECORD(2,1,3,22,70)==USAGE_OK);
    assert(RECORD(2,1,2,23,71)==USAGE_INVALID);
    assert(RECORD(2,1,4,21,80)==USAGE_INVALID);
    assert(RECORD(2,1,4,25,69)==USAGE_INVALID);
    assert(RECORD(2,2,1,1,5)==USAGE_OK);
    assert(RECORD(2,1,5,99,99)==USAGE_INVALID);
    assert(RECORD(2,3,1,1,UINT64_MAX)==USAGE_OVERFLOW);
    assert(RECORD(2,3,1,UINT64_MAX,1)==USAGE_OVERFLOW);
    assert(s.uploaded==23 && s.downloaded==75 && s.last.epoch==2);
#undef RECORD
    puts("PASS usage deltas, repeats, stale data, reset, identity and overflow");
}

/* Two lab snapshots. Each station corresponds to a separate fixture account. */
int main(int argc,char **argv)
{
    (void)argv;
    regression();
    if (argc==1) return 0;
    Usage streams[2]={0};
    for (unsigned round=1;round<=2;round++) {
        for (unsigned i=0;i<2;i++) {
            UsageSample sample={.epoch=1,.sequence=round};
            assert(scanf("%" SCNu64 " %" SCNu64 " %" SCNu64,
                         &sample.customer,&sample.up,&sample.down)==3);
            assert(sample.customer==(i?5u:2u));
            assert(usage_record(&streams[i],sample)==USAGE_OK);
            assert(usage_record(&streams[i],sample)==USAGE_REPEAT);
            if (round==1) {
                streams[i].uploaded=0;
                streams[i].downloaded=0;
            } else {
                printf("USAGE %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
                       sample.customer,streams[i].uploaded,streams[i].downloaded);
            }
        }
    }
    return 0;
}
