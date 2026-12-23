#ifndef KAHAF_NFT_H
#define KAHAF_NFT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Bounded access to /usr/sbin/nft for the two privileged processes, the
 * traffic collector and access enforcement. Each owns one netdev table. */
enum { NFT_TEXT=1024*1024, NFT_ADDRESSES=128 };

typedef struct { char *data; size_t size,used; bool full; } Text;
__attribute__((format(printf,2,3)))
void nft_text(Text *t,const char *format,...);
/* A full buffer reports its whole size, which no caller accepts. */
size_t nft_text_size(const Text *t);

/* Router addresses. Traffic to and from them is not forwarded traffic. */
typedef struct { size_t v4,v6; unsigned char a4[NFT_ADDRESSES][4],a6[NFT_ADDRESSES][16]; } Addresses;
bool nft_addresses(Addresses *out);
/* Fills the sets self4 and self6 of the given table. */
void nft_text_addresses(Text *t,const char *table,const Addresses *a);

/* Runs a fixed program with bounded time and output. */
bool nft_run(const char *program,char *const args[],const char *input,size_t length,char *out,size_t size);

/* A table is "netdev name", always a constant of the caller. */
bool nft_apply(const char *text,size_t length);
bool nft_remove(const char *table);
bool nft_list(const char *table,char out[NFT_TEXT]);
/* Sum over the parts of one listed line, so that the order of set elements
 * does not matter. Destroys the line. */
uint64_t nft_digest(char *line);

/* A flow table lets packets skip the normal path. Whether each one still
 * passes our hooks depends on driver and hardware, so do not guess. */
bool nft_path(bool *offload);
bool nft_offload(char *listing);
/* The interface must exist, be Ethernet and not be a bridge port. */
bool nft_interface(const char *name);
#endif
