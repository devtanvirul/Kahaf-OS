#ifndef KAHAF_BOT_SCREENS_H
#define KAHAF_BOT_SCREENS_H
#include "../policy/bot_link.h"

/* Everything the owner sees and presses. link is what is linked now. Returns
 * false when the session of the bot has ended for good: the panel password is
 * a new one, so the bot has to be connected again. */
bool screens_update(const char *update,const BotLink *link,int64_t wall);
void screens_forget(void);
#endif
