# Kahaf OS for Android

The panel of the router in an app of its own, for the owner's phone. Asked for by the owner on 2026-12-28: control everything, open the routers of customers and the access points too, tell when something needs attention, written in Rust, small and checked for security.

## What it does

- **The panel.** The app shows the page that the router itself sends, so every function of the panel is there and always fits the version on the router. At home it uses the home address, elsewhere the ZeroTier address. It finds out by itself.
- **Other routers.** "Open router page" on the Devices page opens an access point or a customer's router (also one in DHCP mode) in a second window. What such a router needs does not change, see [Customer routers from outside](../openwrt/SERVICE.md#customer-routers-from-outside).
- **Notifications.** Customers whose plan ended or who came into grace (once a day, from 8 in the morning), a new device that belongs to nobody, a router that does not answer twice in a row, and a lost internet line. Since 1.1.0 also customers who say on their page that the bill is paid, at any hour, see [PAYMENT-QR.md](../docs/PAYMENT-QR.md). Needs Kahaf OS 0.58.0 on the router, and 0.59.0 for the last one.
- **Light or dark.** App settings, Appearance: like the phone, light or dark, for the app and the panel in it. Since 1.2.0. A change makes the window again, so the panel asks for the password once if the device does not stay signed in. The pages of other routers keep their own colours.
- **Colours.** Since 1.4.0 the same as the panel of Kahaf OS 0.63.0, with the boat as its icon, see [RIVER.md](../docs/RIVER.md).
- **Lock.** Fingerprint, face or PIN of the phone, after a minute away.

The panel has one session at a time. Signing in with the app signs a computer out, and the other way round. Notifications do not need the session.

## First use

1. Install the APK from [Releases](https://github.com/devtanvirul/kahaf-os/releases), open the app at home on the own Wi-Fi.
2. Enter the address of the panel at home, and the ZeroTier address if there is one. The app comes with no address.
3. Compare the code on the screen with the "SHA-256 fingerprint" in LuCI, Services, Kahaf OS. The app names the line. This step decides whether the phone talks to the right router, so it cannot be skipped.
4. Sign in as usual, allow notifications.

After "Renew certificate" the app asks for the comparison once more. With "Stop the warnings" (line 7 in LuCI) it compares the owner's authority instead, and later renewals need nothing.

## How it is made

Java shows windows and passes on what Android says. Rust decides. There is one function between them, `Core.answer`, with text on both sides. An empty answer means no, so a mistake closes instead of opening.

| Part | What it holds |
| --- | --- |
| `core/src/trust.rs` | Is this certificate the owner's? |
| `core/src/links.rs` | Where may a link or a page lead? |
| `core/src/net.rs` | The app's own requests: is the router there, and the counts for notifications |
| `core/src/watch.rs` | Which notifications follow |
| `core/src/settings.rs` | What the phone remembers |
| `core/src/pages.rs` | The app's own pages, without scripts |
| `app/java/…/Main.java` | The panel, the lock, saving a file |
| `app/java/…/RouterPage.java` | Another router's page, in a process of its own |
| `app/java/…/Look.java` | The look in the background |

Why Java at all: Android offers the web view, the fingerprint and notifications to Java only. It uses no library beyond Android itself.

## Security

- **Certificates.** Trusted is what the owner compared: the fingerprint of one certificate for one address, or one authority with its dates, its use and its own limits. The authorities of the phone do not count, also none that a person or an employer installed. The check runs for every connection, before a password or a key is sent.
- **The panel's window** loads only from the router. The page cannot open files, other apps or other addresses. Android's bridge from a page into an app (`addJavascriptInterface`) is not used.
- **Another router's window** is a separate process with its own storage, emptied at each start. Links, pictures, scripts and requests to another address are refused: the panel, a second router, the internet. Two ways stay as in every browser, because Android shows them to no app: a redirect of a picture or a script, and a WebSocket. Such an answer cannot be read by the page, and the panel refuses requests from other pages by itself. Clear HTTP exists only there, because most such pages have nothing else. An unknown HTTPS certificate there asks first.
- **The key for notifications** is given out by the router after a sign-in. It is good for one question, whose answer holds counts and no name, phone number, amount or MAC address. It cannot sign in or change anything. It ends after 180 days or with a new panel password. See [HTTPS.md](../openwrt/HTTPS.md#counts-for-the-owners-app).
- **On the phone** the settings lie in the app's private folder, without a password in them, and are left out of backups to Google and to a new phone. While the lock is on, the list of recent apps shows no picture of the panel.
- **In this repository** there is no address, password, code or key of any router, and no signing key. `tests/mobile.sh` searches the sources and the APK for them.

What it cannot do: protect a phone that somebody unlocked, or that has a harmful app with full rights. If the phone is lost, choose a new panel password in LuCI. That ends the session, "Stay signed in" and the key.

## Limits

- Android looks about every 15 minutes, later when the phone sleeps for long, and some makers stop such work unless the app may run in the background. It is not an alarm system.
- Away from home it needs ZeroTier on the phone. Without a way to the router nothing is reported, not even that it is silent.
- Android 10 or later.
- Notices in Bengali for customers are not part of it. The app is in English, as the panel.

## Build and test

```
ANDROID_HOME=… bash mobile/build.sh --test OUT.apk        # a key made up for this build
ANDROID_HOME=… KAHAF_KEYSTORE=… KAHAF_KEYSTORE_PASSWORD=… bash mobile/build.sh OUT.apk
bash tests/mobile.sh [APK]            # Rust tests and the search for secrets
bash tests/live_panel.sh app          # against the packaged panel and imitations of it
```

It needs Rust with the targets `aarch64-linux-android` and `armv7-linux-androideabi`, a JDK 17 or later, and from the SDK `platforms;android-36`, `build-tools;36.0.0` and an NDK.

Android installs an update only when it has the signature of the version before. The key is therefore kept by the owner, never in this repository and never in GitHub. When it is lost, the app has to be removed and set up again; nothing on the router is lost.

## Rollback

Remove the app from the phone. The router keeps working with it, without it, and with any older package. An older package than 0.58.0 gives no key, so the app shows the panel and sends no notifications.
