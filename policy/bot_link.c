#define _GNU_SOURCE
#include "bot_link.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LINK "telegram.bot"
#define STATE "bot.state"
static const char link_magic[8]="KBOTLK1",state_magic[8]="KBOTST1";

static bool save(const char *name,const char *temp,const char magic[8],const void *data,size_t size,bool keep)
{
    int fd=open(temp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    bool ok=write(fd,magic,8)==8 && write(fd,data,size)==(ssize_t)size && (!keep || !fsync(fd));
    if (close(fd)) ok=false;
    if (!ok || rename(temp,name)) {
        unlink(temp);
        return false;
    }
    if (keep && (fd=open(".",O_RDONLY|O_DIRECTORY|O_CLOEXEC))>=0) {
        (void)fsync(fd);
        close(fd);
    }
    return true;
}

static bool load(const char *name,const char magic[8],void *data,size_t size)
{
    struct stat st;
    char head[8];
    int fd=open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return false;
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        st.st_size==(off_t)(8+size) && read(fd,head,8)==8 && !memcmp(head,magic,8) &&
        read(fd,data,size)==(ssize_t)size;
    close(fd);
    return ok;
}

bool bot_token_valid(const char *t)
{
    size_t id=strspn(t,"0123456789"),rest;
    if (id<5 || id>16 || t[id]!=':') return false;
    rest=strspn(t+id+1,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-");
    return rest>=30 && !t[id+1+rest] && id+1+rest<BOT_TOKEN;
}

bool bot_link_read(BotLink *out)
{
    BotLink l;
    bool ok=load(LINK,link_magic,&l,sizeof l) && memchr(l.token,0,sizeof l.token) && bot_token_valid(l.token) &&
        l.owner>=0 && memchr(l.name,0,sizeof l.name) && memchr(l.code,0,sizeof l.code);
    if (ok) *out=l;
    else memset(out,0,sizeof *out);
    OPENSSL_cleanse(&l,sizeof l);
    return ok;
}

bool bot_link_write(const BotLink *l) { return save(LINK,LINK ".new",link_magic,l,sizeof *l,true); }

bool bot_link_remove(void)
{
    (void)unlink(LINK ".new");
    return !unlink(LINK) || errno==ENOENT;
}

static bool place(char out[108],const char *runtime,const char *name)
{
    int n=snprintf(out,108,"%s/%s",runtime,name);
    return n>0 && n<108;
}

bool bot_state_write(const char *runtime,const BotState *s)
{
    char name[108],temp[108];
    return place(name,runtime,STATE) && place(temp,runtime,STATE ".new") && save(name,temp,state_magic,s,sizeof *s,false);
}

void bot_state_read(const char *runtime,BotState *out)
{
    BotState s;
    char name[108];
    struct timespec boot;
    memset(out,0,sizeof *out);
    if (!place(name,runtime,STATE) || !load(name,state_magic,&s,sizeof s) || clock_gettime(CLOCK_BOOTTIME,&boot) ||
        s.mode<BOT_NONE || s.mode>BOT_ENDED || s.beat>boot.tv_sec || boot.tv_sec-s.beat>BOT_STALE) return;
    s.user[BOT_USER-1]=0;
    *out=s;
}

bool bot_allowed(unsigned char op)
{
    /* Lists and reports, payments, profiles, plans, devices, speeds, closing an
     * account, search, guest codes, payments to check and Pay next month. */
    return (op>=3 && op<=10) || op==12 || (op>=14 && op<=21) || op==47 || op==51 || op==52 || op==62 ||
        op==78 || op==79 || (op>=84 && op<=87);
}

static bool fresh_code(BotLink *l,int64_t wall)
{
    unsigned char r[4];
    unsigned v;
    do {
        if (RAND_bytes(r,sizeof r)!=1) return false;
        v=(unsigned)r[0]<<24|(unsigned)r[1]<<16|(unsigned)r[2]<<8|r[3];
    } while (v>=4294000000u);
    snprintf(l->code,sizeof l->code,"%06u",v%1000000u);
    l->until=wall+BOT_WAIT;
    l->tries=BOT_TRIES;
    l->owner=0;
    memset(l->name,0,sizeof l->name);
    return true;
}

static void close_code(BotLink *l)
{
    memset(l->code,0,sizeof l->code);
    l->until=l->tries=0;
}

static bool waits(const BotLink *l,int64_t wall)
{
    return *l->code && l->tries>0 && wall<l->until && l->until-wall<=BOT_WAIT;
}

static size_t panel(Admin *bot,const Verifier *v,const char *runtime,const unsigned char *in,
                    unsigned char *out,int64_t wall,bool room)
{
    BotLink l;
    BotState s;
    bool known=bot_link_read(&l);
    size_t size=1;
    if (in[1]==BOT_READ) {
        bot_state_read(runtime,&s);
        memset(out,0,BOT_REPLY);
        out[1]=known;
        out[2]=known && l.owner;
        /* A new panel password ends the key before the bot finds out. */
        out[3]=(unsigned char)(known && admin_bot_check(v,&l.key,wall) ? BOT_ENDED : s.mode);
        if (known && waits(&l,wall)) {
            memcpy(out+4,l.code,BOT_CODE);
            out[10]=(unsigned char)((l.until-wall)>>8);
            out[11]=(unsigned char)(l.until-wall);
        }
        if (known) {
            memcpy(out+12,s.user,strnlen(s.user,BOT_USER));
            memcpy(out+12+BOT_USER,l.name,strlen(l.name));
        }
        size=BOT_REPLY;
    } else if (in[1]==BOT_DROP) {
        OPENSSL_cleanse(bot,sizeof *bot);
        out[0]=bot_link_remove() ? 0 : 7;
    } else if (!room) out[0]=7;
    else {
        bool ok=true;
        if (in[1]==BOT_SAVE) {
            char token[BOT_TOKEN];
            memcpy(token,in+66,BOT_TOKEN);
            size_t used=strnlen(token,BOT_TOKEN);
            ok=used<BOT_TOKEN && bot_token_valid(token);
            for (size_t i=used;ok && i<BOT_TOKEN;i++) ok=!token[i];
            memset(&l,0,sizeof l);
            if (ok) memcpy(l.token,token,used);
            OPENSSL_cleanse(token,sizeof token);
            if (ok && admin_bot(v,wall,&l.key)) { out[0]=5; ok=false; }
        } else ok=known;
        if (ok) {
            /* Whoever was linked before is out at once. */
            OPENSSL_cleanse(bot,sizeof *bot);
            out[0]=!fresh_code(&l,wall) ? 5 : !bot_link_write(&l) ? 7 : 0;
        }
    }
    if (in[1]!=BOT_READ && !out[0]) {
        out[1]=1;
        size=2;
    }
    OPENSSL_cleanse(&l,sizeof l);
    return size;
}

/* A stranger never gets here: the socket belongs to one account of the router,
 * and the key is only in the private file. */
static size_t own(Admin *bot,const Verifier *v,const unsigned char *in,unsigned char *out,
                  int64_t now,int64_t wall,bool room)
{
    BotLink l;
    Stay key;
    size_t size=1;
    memcpy(&key,in+2,sizeof key);
    out[0]=2;
    if (bot_link_read(&l) && !CRYPTO_memcmp(&l.key,&key,sizeof key)) {
        if (in[1]==BOT_OPEN) {
            Ticket t;
            int rc=admin_bot_open(bot,v,&key,now,wall,&t);
            out[0]=!rc ? 0 : rc==FORBIDDEN ? 2 : 5;
            if (!rc) {
                memcpy(out+1,&t,sizeof t);
                size+=sizeof t;
            }
            OPENSSL_cleanse(&t,sizeof t);
        } else if (admin_bot_check(v,&key,wall)==OK) {
            const unsigned char *data=in+2+sizeof key;
            int64_t account=0;
            for (int i=0;i<8;i++) account=account<<8|(i || data[BOT_CODE]<128 ? data[BOT_CODE+i] : 0);
            out[0]=4;
            if (account>0 && memchr(data+BOT_CODE+8,0,BOT_NAME)) {
                out[0]=0;
                out[1]=3;
                size=2;
                if (waits(&l,wall)) {
                    bool right=!CRYPTO_memcmp(data,l.code,BOT_CODE);
                    out[1]=right ? 1 : 2;
                    if (right) {
                        close_code(&l);
                        l.owner=account;
                        memcpy(l.name,data+BOT_CODE+8,BOT_NAME);
                    } else if (--l.tries<=0) close_code(&l);
                    /* A wrong code that cannot be counted must not be free. */
                    if (!room || !bot_link_write(&l)) { out[0]=7; size=1; }
                }
            }
        }
    }
    OPENSSL_cleanse(&key,sizeof key);
    OPENSSL_cleanse(&l,sizeof l);
    return size;
}

size_t bot_request(Admin *admin,Admin *bot,const Verifier *v,const char *runtime,const unsigned char *in,size_t n,
                   unsigned char *out,int64_t now,int64_t wall,bool room)
{
    out[0]=4;
    if (in[1]==BOT_OPEN || in[1]==BOT_TAKE)
        return n==2+sizeof(Stay)+(in[1]==BOT_TAKE ? BOT_CODE+8+BOT_NAME : 0) ? own(bot,v,in,out,now,wall,room) : 1;
    if (n!=(in[1]==BOT_SAVE ? 66u+BOT_TOKEN : 67u) || (in[1]!=BOT_SAVE && in[66]!=1)) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    /* The page asks by itself how the bot is doing. That keeps no session alive. */
    bool allowed=in[1]==BOT_READ ? admin_valid(admin,&t,now) : admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    return panel(bot,v,runtime,in,out,wall,room);
}
