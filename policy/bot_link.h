#ifndef KAHAF_BOT_LINK_H
#define KAHAF_BOT_LINK_H
#include "../backend/admin.h"
#include <stddef.h>

/* What the Telegram bot of the owner needs, in one private file beside the
 * records. Only the billing worker writes it. bot/ reads it. It is no part of
 * the records, so no backup from the panel carries the token. */
enum { BOT_TOKEN=80, BOT_NAME=65, BOT_USER=33, BOT_CODE=6, BOT_WAIT=600, BOT_TRIES=5 };
typedef struct {
    char token[BOT_TOKEN];      /* From @BotFather. Never sent back to a browser. */
    Stay key;                   /* Opens the session of the bot, see admin_bot. */
    char code[BOT_CODE+2];      /* Digits that link one account, empty without a wait. */
    int64_t until,tries;        /* Wall clock of the end, wrong codes that are left. */
    int64_t owner;              /* The one Telegram account that is answered, or 0. */
    char name[BOT_NAME];
} BotLink;
bool bot_link_read(BotLink *out);
bool bot_link_write(const BotLink *link);
bool bot_link_remove(void);
bool bot_token_valid(const char *token);

/* How the bot is doing, for the panel. The bot writes it beside the socket. */
enum BotMode { BOT_SILENT, BOT_NONE, BOT_TRYING, BOT_READY, BOT_REFUSED, BOT_OFFLINE, BOT_TWICE, BOT_ENDED };
enum { BOT_STALE=90 };
typedef struct { int64_t mode,beat; char user[BOT_USER+7]; } BotState;
bool bot_state_write(const char *runtime,const BotState *state);
void bot_state_read(const char *runtime,BotState *out);

/* Requests: version, operation, body.
 *
 * With the ticket (64) of the owner's session first:
 * BOT_READ  1. Reply: zero, 1 with a token, 1 with an account, BotMode, code
 *           (6, zeros without one), seconds left (2), user name of the bot
 *           (BOT_USER) and name of the account (BOT_NAME), zeros behind.
 * BOT_SAVE  the token, zeros behind. Replaces an earlier bot and its account.
 * BOT_WAITS 1. A new code. The account of before is no longer answered.
 * BOT_DROP  1. Deletes everything about the bot.
 *
 * Without one, with the key (56) of the file first. Only the bot asks these:
 * BOT_OPEN  nothing. Reply: zero and a ticket for bot_allowed.
 * BOT_TAKE  code (6), account (8), its name (BOT_NAME). Reply: zero, then 1
 *           linked, 2 wrong, 3 there is no code now. */
enum { BOT_READ=88, BOT_SAVE, BOT_WAITS, BOT_DROP, BOT_OPEN, BOT_TAKE, BOT_REPLY=12+BOT_USER+BOT_NAME };
/* admin is the session of the owner and bot that of the bot. */
size_t bot_request(Admin *admin,Admin *bot,const Verifier *verifier,const char *runtime,
                   const unsigned char *in,size_t n,unsigned char *out,int64_t now,int64_t wall,bool room);
/* The operations of a session of the bot: customers and nothing else. */
bool bot_allowed(unsigned char operation);
#endif
