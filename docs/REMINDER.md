# Payment reminder in the grace period
Since 0.45.0. A message on the Wi-Fi portal, not an SMS. It extends the grace notice of 0.8.0.

## What the customer sees
1. The phone joins the customer Wi-Fi. Its connection check finds the portal, so its sign-in window opens (iPhone) or a notification offers it (most Android phones).
2. The page shows the owner's text, the bill and a countdown. All apps keep their internet meanwhile.
3. After "Close after" seconds, or with "বুঝেছি", the next connection check reaches the real server. The phone can close its window. A web page cannot do that, so the last page says that it may be closed.
4. The next time the phone joins, the same again, until the bill is paid or the grace period ends and the page for an expired plan takes over.

It needs the services "Customer page" and "Access by plan", and the time from the internet. Without a clock that is right, nobody is reminded.

## Days
All in Bangladesh time. The due date is the last paid day. {days} are full days since then, 1 on the first day of the grace period. {left} are days until the last one with internet, 0 on that day. Where a number would read wrong, the words around it change:

| Text | Last day | Without an end |
| --- | --- | --- |
| আগামী {left} দিনের মধ্যে | আজকের মধ্যে | যত দ্রুত সম্ভব |
| {left} | ০ | সীমাহীন |

"{days} দিন পার হয়ে গেছে" becomes "আজই শেষ তারিখ" on day 0, which only happens when the owner expires a customer by hand. {due} is the due date. {date} stays what it was before 0.45.0: in the grace period the last day with internet, afterwards the day it ended.

## The amount
Since 0.57.0 {bill} is what buys the next month today: the monthly fee, plus a thirtieth of it for each day with internet since the plan ended, less the credit. The page lists these parts. After the grace period the amount stays as it is. If the owner blocks or expires a customer by hand, the days end there. Days without internet that lie before a longer grace period or before unblocking are counted once the customer is in grace again: the owner can give them away with "Without overdue days" when recording the payment.

Since 0.60.0 a customer with whom the owner agreed to pay next month sees whole unpaid months instead of days, see [PAY-NEXT-MONTH.md](PAY-NEXT-MONTH.md).

## A new connection
**A phone on this network**, over the router's own Wi-Fi or an access point (LAN to LAN, also several in a row). It asks for an address by broadcast (DHCP). If the router heard nothing from it for 5 seconds before, that is a new connection. A shorter loss of signal, or a walk from one access point to the next, is not. So Wi-Fi switched off and on faster than that may show nothing.

**A phone behind the router of a customer**, since 0.49.0. It asks that router for its address, so nothing here shows that it joined. But every phone checks its connection when it joins a Wi-Fi, and that check comes through. Packets that passed another router have one hop less left (TTL 63 or 127 instead of 64 or 128). For those, every check in the grace period is taken for a new connection and leads to the page. The customer needs no setting for it.

All phones behind one router share its address, so they cannot be told apart. portal/crowd.c decides which check gets the page:
- After somebody closed the page, checks from behind this router succeed for 30 seconds. The phone needs that to see that all is well. A phone that joins in just that half minute gets no page this time.
- A phone that ignored the page asks again by itself, Android after 10 minutes. So one check of the same kind may pass 9.5 to 12 minutes after each one that got the page. A phone of the same kind that joins in just that time may get no page.
- A check that passes is answered by this router as the real server would. The internet of this customer is on, but nobody asks the server at that moment.

A phone may also check without joining, for example after a disturbance. It then gets the page once more. A television or another device without a browser may say "no internet" for some minutes after it was switched on.

## What is answered and what is not
For at most 60 seconds after joining, or 75 after the page was opened, new connections to TCP port 80 lead to the portal. Behind the router of a customer that is so during the whole grace period. HTTPS, DNS and everything else are never touched during the reminder. The portal gives its own address only to connection checks:

- `/generate_204`, `/gen_204` (Android and its variants), `/hotspot-detect.html`, `/library/test/success.html` and `captive.apple.com` (Apple), `/connecttest.txt`, `/ncsi.txt`, `www.msftconnecttest.com`, `www.msftncsi.com` (Windows).

Any other request gets a 307 to its own address, and the device reaches that address directly for 10 minutes. If the portal does not run, the first request is refused and the check goes through after that. If it hangs, the time limit ends the reminder. Behind a router it is left alone for 5 minutes after a refusal or after 10 seconds without an answer. IPv4 only: the customer network of this package has no IPv6. If you add IPv6 there, a phone may check over it and shows no reminder.

## What phones do, checked on 2026-12-24
- iPhone and iPad open the sheet by themselves when the check fails. "Cancel" becomes "Done" once the check succeeds, which the sheet tries again after a page load. "Cancel" before that leaves the Wi-Fi. [WBA captive network behaviour](https://captivebehavior.wballiance.com/), [Apple](https://developer.apple.com/news/?id=q78sq5rv)
- Android shows a notification to tap. The check over HTTP and the one over HTTPS run side by side, and an HTTP redirect means a sign-in page. After that it checks again by itself only after 10 minutes, or when the customer opens the page. [NetworkMonitor](https://android.googlesource.com/platform/frameworks/base.git/+/d40f7dc42eadf94599a6352a05507fa657c7f645/packages/NetworkStack/src/com/android/server/connectivity/NetworkMonitor.java)
- Samsung opens its own small browser more often than others. It treats a changed DNS answer as an attack, so the router never changes one. [MikroTik forum](https://forum.mikrotik.com/t/captive-portal-auto-pop-up-behavior-conflict-samsung-one-ui-vs-xiaomi-infinix-ros-v7-25/274071)

## To try on real phones
Register a test phone, give its customer an end date of yesterday and a grace period of 5 days, and switch both services on. With Android, Samsung and iPhone:
1. Switch Wi-Fi off, wait half a minute, switch it on. Does the window open by itself, or a notification?
2. Leave it alone. Does it count down, and does the phone close it, or show "Done"?
3. Again, with "বুঝেছি" before the end.
4. Again, and use an app with mobile data off while the page is open. Does it work?
5. On Android, ignore the notification. How long does the phone say "Sign in to network"?
6. Record the payment and join again. Nothing may open.

Behind an old router of a customer, with that router as the registered device:
1. Join its Wi-Fi with one phone, then with a second one. Each gets the window or the notification.
2. While the page is open on one, use an app on the other. Does it work?
3. Press "বুঝেছি", wait a minute, switch the Wi-Fi off and on. The page comes again.

Rollback: switch "Access by plan" or "Customer page" off, or install 0.44.0 after setting "Close after" to 10.
