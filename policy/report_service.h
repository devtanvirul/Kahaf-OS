#ifndef KAHAF_REPORT_SERVICE_H
#define KAHAF_REPORT_SERVICE_H
#include "../backend/admin.h"
#include "../native/service.h"
#include "pages.h"

/* One private lab worker, one live login, one outstanding walk. */
enum { REPORT_PACKET=191, REPORT_SCOPE=19, REPORT_TOKEN=16 };
typedef struct {
    unsigned char token[REPORT_TOKEN],scope[REPORT_SCOPE],operation;
    int64_t deadline,utc,version;
    int index;
    union { UsagePages pages; UsageReport chart; } data;
} ReportWalk;

typedef struct {
    Admin admin;
    Verifier verifier;
    sqlite3 *billing,*ledger;
    ReportWalk walk;
} ReportService;

int report_day(int64_t utc);
void report_entry(unsigned char *out,const Entry *e);

/* Both clocks are supplied by the worker, never by the packet. The caller
 * owns INPUT+1 bytes and wipes both buffers after the exchange. */
size_t report_request(ReportService *s,unsigned char *in,size_t n,unsigned char *out,
                      int64_t monotonic,int64_t utc);
#endif
