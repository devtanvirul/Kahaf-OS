# The Telegram bot of the owner
Since 0.61.0, asked for by the owner on 2026-12-29 and approved after two layouts. Everything that the panel can do with a customer works in Telegram too, and customers can be added there. Off until the owner enters a token.

## Set up
1. In Telegram open **@BotFather**, write `/newbot`, choose a name and a user name that ends in `bot`. BotFather answers with a token.
2. Panel, **System**, **Telegram bot**: paste the token and press **Connect**. The card shows the name of the bot and a code of six digits.
3. Open the bot in Telegram, press **Start** and send the code within ten minutes. From then on the bot answers only this account.

Never send the token to anybody and never put it into a chat. Whoever has it can read what is written to the bot. If that happened, use `/revoke` at BotFather and enter the new token.

## What it does
- Menu with counts: ending soon, in grace, expired, paying next month, payments to check, all customers. Writing a name, a number or a MAC address searches.
- A customer: pay, correct or reverse the last payment, Pay next month, plan and access, speed and priority, devices, name, phone and limit, data usage, guest code, delete.
- Add customer, step by step, with a free or a paid plan and a device that is on the network now.
- One message that changes in place. Every change is shown with its result first and needs one **Confirm**. A Confirm of an older screen is refused, and a second tap does not save twice.
- Deleting asks for the customer number, and a backup is made before, as in the panel.

Not in the bot: Wi-Fi, network, Bangla QR, texts, backups, firmware, the page of a customer's router, and messages that come by themselves.

## How it works
`/usr/libexec/kahaf/bot` (bot/, kahaf-bot.init) runs as the user kahaf beside the billing worker. It asks `api.telegram.org` over HTTPS for new messages, so no port is open, and it works from anywhere without ZeroTier. The router needs internet and the right time. It checks the certificate with the roots of the package ca-bundle.

It has no way of its own to the records. It speaks to the billing worker through the code of the panel (native/panel/adapter.c), so the same limits, reviews and tokens hold. Its session is separate from that of the browser: neither signs the other out. The worker opens only the requests in `bot_allowed` (policy/bot_link.c) for that session.

Two private files, both for the user kahaf only:

| File | Holds |
| --- | --- |
| `/etc/kahaf/state/telegram.bot` | Token, a key for the worker, the code while it is valid, the linked account |
| `/var/run/kahaf-admin/bot.state` | What the bot is doing now, for the card. Memory only |

- The panel never sends the token back, and no log holds it.
- The code has eight tries and ten minutes. A wrong try that cannot be counted ends it.
- Only private chats of the linked account count. Everybody else gets no answer, also no refusal.
- A new panel password ends the key. The card then asks for the token again.
- A backup made by LuCI holds the token, because an upgrade with "Keep settings" uses the same list. The encrypted backup of the panel does not hold it.
- Telegram is not end-to-end encrypted for bots: the names, phone numbers and amounts that the owner looks at pass through its servers. Whoever holds the owner's unlocked Telegram can use the bot. Two-step verification in Telegram is recommended.

## When it does not answer
The card on System says why: the token is not accepted, the router does not reach Telegram, another program uses the same bot, or the password changed. In countries where the provider blocks Telegram the router does not reach it either.

## Tests
`bash tests/bot.sh` runs the bot of the package against the packaged worker and a local server that answers like Telegram, with made-up customers. `bash tests/bot.sh serve DIR` prints every screen. The card is tested in tests/live_checks.py, the start in tests/init.sh. The real Telegram and the real router were not tried.

## Rollback
**Disconnect bot** on the System page stops it at once and deletes the token. Do this before going back to an older version: that one ignores the file, but the token would stay in it. Records do not change.
