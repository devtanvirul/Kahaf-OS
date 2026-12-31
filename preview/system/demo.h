/* The whole system in a browser. The programs of the router are compiled as
 * they are. Only what the hardware and the kernel do is played here: the clock,
 * the sockets, the neighbour table, the nft counters and the root helper. Never
 * staged for OpenWrt. */
#ifndef KAHAF_DEMO_H
#define KAHAF_DEMO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DEMO_STATE "/state"
#define DEMO_RUN "/run"
#define DEMO_LEASES "/tmp/dhcp.leases"
enum { DEMO_UID=1000, NET_HOME=2, NET_CUSTOMER=3, NET_GUEST=4, GADGETS=40 };
/* A phone, computer or router of the played house. */
typedef struct {
    unsigned char mac[6];
    int net;                 /* the bridge */
    unsigned char last;      /* of its address */
    const char *name,*port;  /* where the bridge learned it */
    bool here;
    int daily;               /* MB on a usual day */
} Gadget;
extern Gadget gadgets[GADGETS];
extern int gadget_count;
void gadget_address(const Gadget *g,unsigned char out[4]);
Gadget *gadget_at(uint32_t peer);

/* The played clock. */
extern int64_t clock_offset,clock_frozen,clock_begun; /* ms */
int64_t demo_now(void);                               /* UTC ms */

/* writer.c */
bool writer_boot(void);
size_t writer_request(unsigned char *in,size_t n,unsigned char *out);
void writer_idle(void);
/* helper.c */
size_t helper_request(const unsigned char *in,size_t n,unsigned char *out,size_t size);
bool helper_written(void); /* once after a firmware was "written" */
bool helper_on(int option);
bool helper_plain(void);
/* phone.c */
char *phone_request(uint32_t peer,const char *raw,size_t n,size_t *size);
int phone_access(uint32_t peer);
void phone_sign(int value);
struct sqlite3;
/* The owner's name, phone and note on the customer pages, or only the table. */
bool phone_texts(struct sqlite3 *db,const char *head);
#endif
