/* The Telegram bot of the owner: customers and nothing else. It asks Telegram
 * for new messages, so no port is open for it. It changes nothing by itself.
 * Every request goes to the billing worker, with the same checks as the panel.
 * It reads one private file, see policy/bot_link.h, and never writes the token. */
#define _GNU_SOURCE
#include "desk.h"
#include "json.h"
#include "screens.h"
#include "telegram.h"
#include <inttypes.h>
#include <openssl/crypto.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { WAIT=25, BEAT=20, REST=5, REST_MOST=60 };
static volatile sig_atomic_t ending;
static const char *runtime;
static BotLink linked;
static struct stat known;
static BotState state;

static void end(int signal) { (void)signal; ending=1; }

static int64_t moment(void)
{
    struct timespec t;
    return clock_gettime(CLOCK_BOOTTIME,&t) ? 0 : t.tv_sec;
}

static void tell(int64_t mode)
{
    int64_t now=moment();
    if (mode==state.mode && now-state.beat<BEAT) return;
    state.mode=mode;
    state.beat=now;
    (void)bot_state_write(runtime,&state);
}

/* The panel changed something, or the program has to end. */
static bool moved(void)
{
    struct stat s;
    if (ending) return true;
    tell(state.mode);
    if (stat("telegram.bot",&s)) memset(&s,0,sizeof s);
    return s.st_ino!=known.st_ino || s.st_mtim.tv_sec!=known.st_mtim.tv_sec || s.st_mtim.tv_nsec!=known.st_mtim.tv_nsec;
}

static void rest(int seconds)
{
    while (seconds-- && !moved()) sleep(1);
}

/* Reads the file again. True if it is another bot than before. */
static bool reload(void)
{
    char before[BOT_TOKEN];
    memcpy(before,linked.token,sizeof before);
    if (stat("telegram.bot",&known)) memset(&known,0,sizeof known);
    bool any=bot_link_read(&linked),other=CRYPTO_memcmp(before,linked.token,sizeof before)!=0;
    OPENSSL_cleanse(before,sizeof before);
    desk_key(any ? &linked.key : NULL);
    if (other) telegram_token(linked.token);
    return other;
}

/* The mode after an answer that was not good. */
static int64_t trouble(int status) { return status==401 || status==404 ? BOT_REFUSED : status==409 ? BOT_TWICE : BOT_OFFLINE; }

static bool greet(void)
{
    const char *reply;
    int status=telegram_call("getMe","{}",20,moved,&reply);
    if (status!=200 || !json_text(json_get(json_get(json_open(reply),"result"),"username"),state.user,BOT_USER)) {
        tell(status==200 ? BOT_OFFLINE : trouble(status));
        return false;
    }
    /* A bot that was used elsewhere before may still send its messages there. */
    telegram_call("deleteWebhook","{}",20,moved,&reply);
    telegram_call("setMyCommands","{\"commands\":[{\"command\":\"start\",\"description\":\"Menu\"},{\"command\":\"add\",\"description\":\"Add customer\"}]}",20,moved,&reply);
    return true;
}

int main(int argc,char **argv)
{
    if (argc!=3 || !geteuid() || chdir(argv[1])) return 1;
    runtime=argv[2];
    umask(0077);
    /* The token and the key are in memory. */
    prctl(PR_SET_DUMPABLE,0);
    struct sigaction quit={.sa_handler=end};
    sigaction(SIGTERM,&quit,NULL);
    sigaction(SIGINT,&quit,NULL);
    signal(SIGPIPE,SIG_IGN);
    int64_t next=0;
    int pause=REST;
    bool ready=false,ended=false;
    while (!ending) {
        if (moved() || !*linked.token) {
            Stay key=linked.key;
            if (reload()) {
                screens_forget();
                memset(&state,0,sizeof state);
                ready=false;
                next=0;
                pause=REST;
            }
            if (CRYPTO_memcmp(&key,&linked.key,sizeof key)) ended=false;
            OPENSSL_cleanse(&key,sizeof key);
        }
        if (!*linked.token) { tell(BOT_NONE); rest(2); continue; }
        if (!telegram_start()) { tell(BOT_OFFLINE); rest(REST_MOST); continue; }
        if (!ready) {
            tell(BOT_TRYING);
            if (!(ready=greet())) {
                rest(pause);
                pause=pause*2>REST_MOST ? REST_MOST : pause*2;
                continue;
            }
            pause=REST;
            tell(ended ? BOT_ENDED : BOT_READY);
        }
        char body[200];
        const char *reply,*all,*update;
        int64_t number;
        snprintf(body,sizeof body,"{\"offset\":%" PRId64 ",\"limit\":1,\"timeout\":%d,\"allowed_updates\":[\"message\",\"callback_query\"]}",next,
            /* After trouble a short question first, so that the panel soon shows that it is over. */
            state.mode==BOT_READY || state.mode==BOT_ENDED ? WAIT : 0);
        int status=telegram_call("getUpdates",body,WAIT+15,moved,&reply);
        if (moved()) continue;
        if (status!=200 || !(all=json_open(reply))) {
            int64_t wait=0;
            if (status==429) json_number(json_get(json_get(json_open(reply),"parameters"),"retry_after"),&wait);
            tell(trouble(status));
            if (status==401 || status==404) ready=false;
            rest(wait>0 && wait<600 ? (int)wait : pause);
            pause=pause*2>REST_MOST ? REST_MOST : pause*2;
            continue;
        }
        pause=REST;
        tell(ended ? BOT_ENDED : BOT_READY);
        if (!(update=json_item(json_get(all,"result"),0))) continue;
        /* Whatever happens with it, it is not asked for again. */
        if (json_number(json_get(update,"update_id"),&number)) next=number+1;
        ended=!screens_update(update,&linked,(int64_t)time(NULL));
        tell(ended ? BOT_ENDED : BOT_READY);
    }
    telegram_close();
    desk_key(NULL);
    OPENSSL_cleanse(&linked,sizeof linked);
    return 0;
}
