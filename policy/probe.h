#ifndef KAHAF_PROBE_H
#define KAHAF_PROBE_H
#include "../backend/admin.h"
#include <stddef.h>

/* Is the internet there for the router itself? A route, and an answer from
 * outside through the DNS service of the router. The question has a random
 * name below example.com, so an old answer cannot stand in for a new one. */
enum { PROBE=68, PROBE_REPLY=5 };
enum ProbeDns { PROBE_SILENT, PROBE_ANSWER, PROBE_REFUSED, PROBE_ABSENT };

/* Reply: status, 1 for an IPv4 default route, DNS result, milliseconds. The
 * caller waits here for 1.5 seconds at most. */
size_t probe_request(Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now);
#endif
