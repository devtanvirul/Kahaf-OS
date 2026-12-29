# Your own words on the customer pages · 0.64.0

On 2026-12-29 the owner asked to change every text and every button of the customer pages in the panel, to have a WhatsApp button that opens a link of their choice, and to see something else than a boat for the days left. The ring was chosen from samples. The boat then also left the dashboard, and the counts became boxes. Billing rules, records and the frozen emulator v7.3 are untouched.

## Portal texts

In the panel: **Portal texts**. The list is sorted by page: Bill due, Expired, Internet on, Money sent, New device, Blocked, Pay next month. **All buttons**, **WhatsApp**, **Messages** and **Name & phone** gather what belongs together.

- The phone beside the fields shows the page of a sample customer. It is drawn by the router with the same code as the real page, and it changes while you type.
- Texts that a page can do without have a **Show** switch. The others cannot be empty.
- `{n}`, `{date}`, `{bill}`, `{from}` and `{to}` stand for the value of that place, for example the number of days.
- **Save** applies to the next page that a customer opens. **Standard texts** brings back the words of this version.
- The six messages, the network name and the support phone are the same settings as under Billing portal.

## The WhatsApp button

Enter a phone number, 8 to 15 digits with or without `+`, or a link that begins with `https://`, for example a WhatsApp group or business link. A number opens the chat with it. If the field is empty, the support phone is used. Choose the pages that show the button: bill due, expired, internet on, money sent, new device, blocked. It can be changed at any time.

As long as no page is chosen, the button shows only where it was before: beside the apps that stay open on the expired pages.

A customer whose line is off can open the link only through mobile data, or when **Open after expiry** is on, see [PAYMENT-QR.md](PAYMENT-QR.md).

## The ring

Beside "days left" a ring shows how much of the month remains: green, orange in the last three days, red on the last day. The panel shows the same ring in the line of a customer. In the live graph a small ring marks the newest reading.

## How it is built

- policy/words.h lists every word with its standard text, its limit and its place. The number of a word is stored, so new ones are added at the end only.
- The words of the owner are in the file `words` in the folder of the records, readable by the service only, 16 KB at most. A missing file means the standard words. A damaged one too, it is never shown in part.
- Reading, saving and the sample page are the operations 94, 95 and 96. They need the signed-in owner and are refused to the Telegram bot. Links are checked by the router and by the page, and every text is escaped when it is drawn.
- The customer page is still one answer without a script, a font, a picture file or a request to elsewhere.

## Tests

tests/portal/words.c checks the file, wrong files, that each of the words stands on its sample page and none is fixed, the links, and the colours of the ring. tests/portal_service.sh reads own words from the real customer page. The "portal texts" step in tests/live_checks.py goes through every place, the live sample, hidden and refused texts, the WhatsApp link and its pages, and the standard texts. tests/billing_panel.sh and tests/live_panel.sh go through everything else on the new design.

Not tested: the real router, a real phone, the real WhatsApp.

## Backup and rollback

The backups of the panel hold the messages, the network name and the support phone, but not the other words and not the WhatsApp link. The backup file of LuCI is separate, see [IMAGE.md](IMAGE.md).

Install 0.63.0: it ignores the file `words` and shows its own texts. Installed again, 0.64.0 uses the file as before. In the source: revert the commit.
