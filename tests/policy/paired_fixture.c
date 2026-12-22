#include "../../policy/pair.h"
#include <sys/stat.h>
#include <time.h>
int main(void)
{
    umask(0077);
    HistorySummary summary;
    time_t now=time(NULL);
    if (pair_snapshot("paired-copy",now,&summary)!=OK) return 1;
    PairReview *review=NULL;
    PairImpact impact;
    if (pair_review("paired-copy",now,&review,&impact)) return 1;
    int rc=pair_recheck(review,now);
    pair_close(review);
    return rc || impact.current.up!=9007199254741014ULL || impact.saved.up!=impact.current.up ||
        impact.current.down!=70 || impact.saved.down!=70 || impact.saved.days_by_customer!=1;
}
