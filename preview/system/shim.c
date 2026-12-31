/* What the kernel and libcrypto do for the programs of the router. */
#define _GNU_SOURCE
#include "demo.h"
#include "control/control.h"
#include <emscripten.h>
#include <emscripten/html5.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/neighbour.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <netinet/in.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/timex.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* ---- the clock */
int64_t clock_offset,clock_frozen,clock_begun;

int64_t demo_now(void)
{
    return clock_frozen ? clock_frozen : (int64_t)emscripten_date_now()+clock_offset;
}

int __wrap_clock_gettime(clockid_t id,struct timespec *t)
{
    /* A session follows the monotonic clock, so another day does not end it. */
    int64_t ms=id==CLOCK_REALTIME ? demo_now() : id==CLOCK_BOOTTIME ? demo_now()-clock_begun :
        (int64_t)emscripten_get_now()+1000000;
    t->tv_sec=ms/1000;
    t->tv_nsec=(long)(ms%1000)*1000000;
    return 0;
}

time_t __wrap_time(time_t *out)
{
    time_t t=demo_now()/1000;
    if (out) *out=t;
    return t;
}

int __wrap_adjtimex(struct timex *t) { t->status=STA_PLL; return 0; }

/* ---- who runs this, and what a file system of the browser lacks */
uid_t __wrap_geteuid(void) { return DEMO_UID; }
uid_t __wrap_getuid(void) { return DEMO_UID; }
gid_t __wrap_getegid(void) { return DEMO_UID; }
gid_t __wrap_getgid(void) { return DEMO_UID; }
/* Every file belongs to that account. The socket of the owner's program is a
 * name only, since its requests arrive as calls. */
extern int __real_stat(const char *path,struct stat *st);
extern int __real_lstat(const char *path,struct stat *st);
extern int __real_fstat(int fd,struct stat *st);
static int mine(int rc,struct stat *st) { st->st_uid=st->st_gid=DEMO_UID; return rc; }
int __wrap_stat(const char *path,struct stat *st) { return mine(__real_stat(path,st),st); }
int __wrap_fstat(int fd,struct stat *st) { return mine(__real_fstat(fd,st),st); }
int __wrap_lstat(const char *path,struct stat *st)
{
    if (strcmp(path,DEMO_RUN "/control.sock")) return mine(__real_lstat(path,st),st);
    *st=(struct stat){.st_mode=S_IFSOCK|0600,.st_nlink=1};
    return mine(0,st);
}
/* The flash of the router. */
int __wrap_statvfs(const char *path,struct statvfs *st)
{
    (void)path;
    *st=(struct statvfs){.f_bsize=4096,.f_frsize=4096,.f_blocks=17152,.f_bfree=11800,.f_bavail=11800};
    return 0;
}
int __wrap_flock(int fd,int how) { (void)fd; (void)how; return 0; }
int __wrap_renameat2(int a,const char *from,int b,const char *to,unsigned flags)
{
    (void)a; (void)b;
    if ((flags&1) && !access(to,F_OK)) { errno=EEXIST; return -1; }
    return rename(from,to);
}
ssize_t __wrap_getrandom(void *out,size_t n,unsigned flags) { (void)flags; return getentropy(out,n) ? -1 : (ssize_t)n; }

unsigned __wrap_if_nametoindex(const char *name)
{
    return !strcmp(name,"br-lan") ? NET_HOME : !strcmp(name,"br-customers") ? NET_CUSTOMER : !strcmp(name,"br-kguest") ? NET_GUEST : 0;
}
static const char *const ports[]={"lan1","lan2","lan3","phy0-ap0","phy0-ap1","phy1-ap0","phy1-ap1","phy1-ap2"};
char *__wrap_if_indextoname(unsigned index,char *out)
{
    if (index<10 || index>=10+sizeof ports/sizeof *ports) return NULL;
    return strcpy(out,ports[index-10]);
}

/* ---- the devices of the house */
Gadget gadgets[GADGETS];
int gadget_count;

void gadget_address(const Gadget *g,unsigned char out[4])
{
    const unsigned char net[][4]={{192,168,1,0},{10,66,0,0},{10,77,0,0}};
    memcpy(out,net[g->net-NET_HOME],3);
    out[3]=g->last;
}

Gadget *gadget_at(uint32_t peer)
{
    for (int i=0;i<gadget_count;i++) {
        unsigned char a[4];
        gadget_address(gadgets+i,a);
        if (((uint32_t)a[0]<<24|(uint32_t)a[1]<<16|(uint32_t)a[2]<<8|a[3])==peer) return gadgets+i;
    }
    return NULL;
}

/* ---- sockets: the owner's program, the root helper, the neighbour table, the name server */
enum { TO_NONE, TO_WRITER, TO_HELPER, TO_KERNEL, TO_NAMES, LINES=8, ANSWER=32768 };
typedef struct { int fd,kind; size_t size; unsigned char data[ANSWER]; } Line;
static Line lines[LINES]; /* fd 0: free */

static Line *line_of(int fd)
{
    for (Line *l=lines;fd>0 && l<lines+LINES;l++) if (l->fd==fd) return l;
    return NULL;
}

int __wrap_socket(int family,int type,int protocol)
{
    (void)type; (void)protocol;
    Line *l=lines;
    while (l<lines+LINES && l->fd) l++;
    /* The number of a real file, so that close() works. */
    int fd=l<lines+LINES ? open("/dev/null",O_RDWR) : -1;
    if (fd<0) { errno=EMFILE; return -1; }
    l->fd=fd;
    l->kind=family==AF_NETLINK ? TO_KERNEL : TO_NONE;
    l->size=0;
    return fd;
}

extern int __real_close(int fd);
int __wrap_close(int fd)
{
    Line *l=line_of(fd);
    if (l) l->fd=0;
    return __real_close(fd);
}

int __wrap_connect(int fd,const struct sockaddr *to,socklen_t size)
{
    Line *l=line_of(fd);
    (void)size;
    if (l && to->sa_family==AF_INET && ((const struct sockaddr_in *)to)->sin_port==htons(53)) { l->kind=TO_NAMES; return 0; }
    if (!l || to->sa_family!=AF_UNIX) { errno=ENETUNREACH; return -1; }
    const char *path=((const struct sockaddr_un *)to)->sun_path;
    l->kind=!strcmp(path,CONTROL_SOCKET) ? TO_HELPER : !strcmp(path,DEMO_RUN "/control.sock") ? TO_WRITER : TO_NONE;
    if (l->kind!=TO_NONE) return 0;
    errno=ENOENT;
    return -1;
}

int __wrap_setsockopt(int fd,int level,int name,const void *value,socklen_t size)
{
    (void)fd; (void)size;
    if (level==IPPROTO_IP && name==IP_TOS) phone_sign(*(const int *)value>>2);
    return 0;
}

int __wrap_getsockopt(int fd,int level,int name,void *value,socklen_t *size)
{
    Line *l=line_of(fd);
    if (!l || level!=SOL_SOCKET || name!=SO_PEERCRED || *size<sizeof(struct ucred)) return -1;
    *(struct ucred *)value=(struct ucred){.pid=1,.uid=l->kind==TO_HELPER ? 0 : DEMO_UID,.gid=l->kind==TO_HELPER ? 0 : DEMO_UID};
    *size=sizeof(struct ucred);
    return 0;
}

static void attribute(struct nlmsghdr *h,unsigned short type,const void *data,size_t size)
{
    struct rtattr *a=(struct rtattr *)((char *)h+NLMSG_ALIGN(h->nlmsg_len));
    a->rta_type=type;
    a->rta_len=(unsigned short)RTA_LENGTH(size);
    memcpy(RTA_DATA(a),data,size);
    h->nlmsg_len=NLMSG_ALIGN(h->nlmsg_len)+RTA_ALIGN(a->rta_len);
}

/* RTM_GETNEIGH: all entries of a family, or the one for an address. */
static void kernel(Line *l,const unsigned char *in,size_t n)
{
    struct { struct nlmsghdr head; struct ndmsg body; struct rtattr attr; unsigned char address[4]; } ask={0};
    memcpy(&ask,in,n<sizeof ask ? n : sizeof ask);
    bool all=(ask.head.nlmsg_flags&NLM_F_DUMP)==NLM_F_DUMP,found=false;
    memset(l->data,0,sizeof l->data);
    l->size=0;
    for (int i=0;i<gadget_count && l->size+256<sizeof l->data;i++) {
        const Gadget *g=gadgets+i;
        unsigned char address[4];
        gadget_address(g,address);
        if (!g->here || (!all && (g->net!=ask.body.ndm_ifindex || memcmp(address,ask.address,4)))) continue;
        struct nlmsghdr *h=(struct nlmsghdr *)(l->data+l->size);
        struct ndmsg *body=NLMSG_DATA(h);
        *h=(struct nlmsghdr){.nlmsg_len=NLMSG_LENGTH(sizeof *body),.nlmsg_type=RTM_NEWNEIGH,.nlmsg_seq=1,.nlmsg_flags=all ? NLM_F_MULTI : 0};
        bool bridge=ask.body.ndm_family==AF_BRIDGE;
        int port=0;
        while (port<(int)(sizeof ports/sizeof *ports) && strcmp(ports[port],g->port)) port++;
        *body=(struct ndmsg){.ndm_family=bridge ? AF_BRIDGE : AF_INET,.ndm_ifindex=bridge ? 10+port : g->net,.ndm_state=NUD_REACHABLE};
        attribute(h,NDA_LLADDR,g->mac,6);
        if (bridge) attribute(h,NDA_MASTER,&(uint32_t){(uint32_t)g->net},4);
        else {
            attribute(h,NDA_DST,address,4);
            attribute(h,NDA_CACHEINFO,&(struct nda_cacheinfo){.ndm_confirmed=(unsigned)(i*7%20*sysconf(_SC_CLK_TCK))},sizeof(struct nda_cacheinfo));
        }
        l->size+=NLMSG_ALIGN(h->nlmsg_len);
        found=true;
    }
    if (!all && found) return;
    struct nlmsghdr *h=(struct nlmsghdr *)(l->data+l->size);
    *h=(struct nlmsghdr){.nlmsg_len=NLMSG_LENGTH(all ? 4 : sizeof(struct nlmsgerr)),.nlmsg_type=all ? NLMSG_DONE : NLMSG_ERROR,.nlmsg_seq=1};
    if (!all) ((struct nlmsgerr *)NLMSG_DATA(h))->error=-ENOENT;
    l->size+=NLMSG_ALIGN(h->nlmsg_len);
}

ssize_t __wrap_send(int fd,const void *data,size_t n,int flags)
{
    Line *l=line_of(fd);
    (void)flags;
    if (!l || l->kind==TO_NONE) return -1;
    if (l->kind==TO_KERNEL) kernel(l,data,n);
    else if (l->kind==TO_NAMES) {
        /* "No such name", as from a server outside. */
        if (n>sizeof l->data || n<12) return -1;
        memcpy(l->data,data,n);
        l->data[2]|=0x80;
        l->data[3]=3;
        l->size=n;
    }
    else if (l->kind==TO_HELPER) l->size=helper_request(data,n,l->data,sizeof l->data);
    else {
        unsigned char in[8192];
        if (n>sizeof in) return -1;
        memcpy(in,data,n);
        l->size=writer_request(in,n,l->data);
    }
    return (ssize_t)n;
}

ssize_t __wrap_sendto(int fd,const void *data,size_t n,int flags,const struct sockaddr *to,socklen_t size)
{
    (void)to; (void)size;
    return __wrap_send(fd,data,n,flags);
}

ssize_t __wrap_recv(int fd,void *out,size_t n,int flags)
{
    Line *l=line_of(fd);
    (void)flags;
    if (!l || !l->size) return -1;
    memcpy(out,l->data,l->size<n ? l->size : n);
    ssize_t size=(ssize_t)l->size;
    l->size=0;
    return size;
}

ssize_t __wrap_recvfrom(int fd,void *out,size_t n,int flags,struct sockaddr *from,socklen_t *size)
{
    if (from && *size>=sizeof(struct sockaddr_nl)) {
        *(struct sockaddr_nl *)from=(struct sockaddr_nl){.nl_family=AF_NETLINK};
        *size=sizeof(struct sockaddr_nl);
    }
    return __wrap_recv(fd,out,n,flags);
}

/* ---- the part of libcrypto that these programs use */
typedef struct { uint32_t h[8]; uint64_t bytes; unsigned char block[64]; } Hash;
struct evp_md_ctx_st { Hash hash; };
struct evp_md_st { int unused; };

static void mix(Hash *s)
{
    static uint32_t k[64];
    uint32_t w[64],v[8];
    if (!k[0]) for (uint32_t n=2,i=0;i<64;n++) {
        bool prime=true;
        for (uint32_t d=2;d*d<=n && prime;d++) prime=n%d;
        if (!prime) continue;
        /* The first 32 bits after the point of the cube root, found by bits. */
        __uint128_t want=(__uint128_t)n<<96,root=0;
        for (int b=35;b>=0;b--) { __uint128_t t=root|(__uint128_t)1<<b; if (t*t*t<=want) root=t; }
        k[i++]=(uint32_t)root;
    }
    for (int i=0;i<16;i++) w[i]=(uint32_t)s->block[4*i]<<24|(uint32_t)s->block[4*i+1]<<16|(uint32_t)s->block[4*i+2]<<8|s->block[4*i+3];
#define R(x,n) ((x)>>(n)|(x)<<(32-(n)))
    for (int i=16;i<64;i++) w[i]=w[i-16]+(R(w[i-15],7)^R(w[i-15],18)^w[i-15]>>3)+w[i-7]+(R(w[i-2],17)^R(w[i-2],19)^w[i-2]>>10);
    memcpy(v,s->h,sizeof v);
    for (int i=0;i<64;i++) {
        uint32_t a=v[7]+(R(v[4],6)^R(v[4],11)^R(v[4],25))+((v[4]&v[5])^(~v[4]&v[6]))+k[i]+w[i];
        uint32_t b=(R(v[0],2)^R(v[0],13)^R(v[0],22))+((v[0]&v[1])^(v[0]&v[2])^(v[1]&v[2]));
        memmove(v+1,v,28);
        v[4]+=a;
        v[0]=a+b;
    }
    for (int i=0;i<8;i++) s->h[i]+=v[i];
}
static void begin(Hash *s)
{
    *s=(Hash){.h={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}};
}
static void more(Hash *s,const unsigned char *p,size_t n)
{
    while (n--) {
        s->block[s->bytes++%64]=*p++;
        if (!(s->bytes%64)) mix(s);
    }
}
static void end(Hash *s,unsigned char out[32])
{
    uint64_t bits=s->bytes*8;
    more(s,(const unsigned char[]){0x80},1);
    while (s->bytes%64!=56) more(s,(const unsigned char[]){0},1);
    for (int i=56;i>=0;i-=8) more(s,&(unsigned char){(unsigned char)(bits>>i)},1);
    for (int i=0;i<32;i++) out[i]=(unsigned char)(s->h[i/4]>>(24-8*(i%4)));
}
static void seal(const unsigned char *key,size_t length,const unsigned char *data,size_t n,unsigned char out[32])
{
    unsigned char pad[64]={0},inner[32];
    Hash s;
    if (length>64) { begin(&s); more(&s,key,length); end(&s,pad); }
    else memcpy(pad,key,length);
    for (int i=0;i<64;i++) pad[i]^=0x36;
    begin(&s); more(&s,pad,64); more(&s,data,n); end(&s,inner);
    for (int i=0;i<64;i++) pad[i]^=0x36^0x5c;
    begin(&s); more(&s,pad,64); more(&s,inner,32); end(&s,out);
}

static const EVP_MD sha;
const EVP_MD *EVP_sha256(void) { return &sha; }
EVP_MD_CTX *EVP_MD_CTX_new(void) { return calloc(1,sizeof(EVP_MD_CTX)); }
void EVP_MD_CTX_free(EVP_MD_CTX *c) { free(c); }
int EVP_DigestInit_ex(EVP_MD_CTX *c,const EVP_MD *m,ENGINE *e) { (void)m; (void)e; begin(&c->hash); return 1; }
int EVP_DigestUpdate(EVP_MD_CTX *c,const void *p,size_t n) { more(&c->hash,p,n); return 1; }
int EVP_DigestFinal_ex(EVP_MD_CTX *c,unsigned char *out,unsigned *n) { end(&c->hash,out); if (n) *n=32; return 1; }
unsigned char *HMAC(const EVP_MD *m,const void *key,int length,const unsigned char *data,size_t n,unsigned char *out,unsigned *size)
{
    (void)m;
    seal(key,(size_t)length,data,n,out);
    if (size) *size=32;
    return out;
}
int CRYPTO_memcmp(const void *a,const void *b,size_t n)
{
    const unsigned char *x=a,*y=b;
    int diff=0;
    while (n--) diff|=*x++^*y++;
    return diff;
}
void OPENSSL_cleanse(void *p,size_t n) { explicit_bzero(p,n); }
int RAND_bytes(unsigned char *out,int n)
{
    for (int at=0;at<n;at+=256) if (getentropy(out+at,(size_t)(n-at<256 ? n-at : 256))) return 0;
    return 1;
}
/* The password of the demo is no secret, so the browser does not wait for the
 * 600000 rounds that a router takes. */
int PKCS5_PBKDF2_HMAC(const char *pass,int length,const unsigned char *salt,int size,int rounds,const EVP_MD *m,int n,unsigned char *out)
{
    unsigned char text[64]={0},block[32],sum[32];
    (void)m;
    if (size>60 || n!=32) return 0;
    memcpy(text,salt,(size_t)size);
    text[size+3]=1;
    seal((const unsigned char *)pass,(size_t)length,text,(size_t)size+4,block);
    memcpy(sum,block,32);
    for (int i=1;i<(rounds<500 ? rounds : 500);i++) {
        seal((const unsigned char *)pass,(size_t)length,block,32,block);
        for (int k=0;k<32;k++) sum[k]^=block[k];
    }
    memcpy(out,sum,32);
    return 1;
}
/* A sealed backup leaves the demo in no form. */
int EVP_PBE_scrypt(const char *p,size_t a,const unsigned char *s,size_t b,uint64_t n,uint64_t r,uint64_t q,uint64_t m,unsigned char *k,size_t l)
{
    (void)p; (void)a; (void)s; (void)b; (void)n; (void)r; (void)q; (void)m; (void)k; (void)l;
    return 0;
}
EVP_CIPHER_CTX *EVP_CIPHER_CTX_new(void) { return NULL; }
void EVP_CIPHER_CTX_free(EVP_CIPHER_CTX *c) { (void)c; }
const EVP_CIPHER *EVP_aes_256_gcm(void) { return NULL; }
int EVP_CipherInit_ex(EVP_CIPHER_CTX *c,const EVP_CIPHER *t,ENGINE *e,const unsigned char *k,const unsigned char *i,int s) { (void)c; (void)t; (void)e; (void)k; (void)i; (void)s; return 0; }
int EVP_CipherUpdate(EVP_CIPHER_CTX *c,unsigned char *o,int *n,const unsigned char *i,int m) { (void)c; (void)o; (void)n; (void)i; (void)m; return 0; }
int EVP_CIPHER_CTX_ctrl(EVP_CIPHER_CTX *c,int t,int a,void *p) { (void)c; (void)t; (void)a; (void)p; return 0; }
int EVP_CipherFinal_ex(EVP_CIPHER_CTX *c,unsigned char *o,int *n) { (void)c; (void)o; (void)n; return 0; }
