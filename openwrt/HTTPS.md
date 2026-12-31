# Dedicated admin HTTPS · 08a.4

The 0.4.0 package introduced a separate C process for the private read panel.
The worker still owns the SQLite session and verifier. Both processes run
as kahaf:kahaf under procd. Treat this account as trusted across both
components. Never reuse it for LuCI, customer traffic or extensions.

## Boundaries

* Both UCI flags `main.enabled` and `main.https` default to 0. The second
  init script requires explicit `management` and `customer` Linux L3 device
  names and one numeric `address`. There is no port assignment, automatic
  interface selection, listener on all addresses, HTTP redirect or firewall edit.
* The daemon checks that the names identify distinct existing interfaces and
  the requested RFC1918 or ULA address belongs to the up management device.
  It binds TCP 8443 to the address and verifies SO_BINDTODEVICE. IPv6 uses
  IPV6_V6ONLY. One process serves one address. There is no fallback.
* While a device or the address is missing, or the port is taken, the daemon
  keeps running without a listener and tries again every two seconds. The
  reason goes to the system log once. When the management device is created
  again, as LuCI does on a restart of the interface, or loses the address, the
  listener and its open sessions are closed. A new one passes every check above.
  Wrong arguments, a missing key or a certificate for another address still end
  the program. The one-use enrollment mode does not wait at its start.
* These tests assume trusted role assignments and separate routed links.
  Shared bridges, customer traffic proxied onto management, a reversed UCI
  role mapping or a compromised management peer are outside this guarantee.
  Verify real ingress, firewall policy, VLANs, port mapping and topology
  independently before considering hardware. Keep WAN, LAN4 and AX12 untouched.
* A private directory /etc/kahaf/tls must already contain server.crt
  (PEM chain with IP SAN) and server.key (matching private key owned by kahaf,
  mode 0600). Isolate the entire IP origin, including other ports, because
  cookies do not isolate ports. Browser trust, clock, renewal and secure
  provisioning must be designed separately. The [0.5.0 offline helper](INSTALL.md) can create and rotate a private lab identity. No key, password, test record,
  Python runtime or automatic credential generation ships in the APK.
* TLS 1.2 or newer, HTTP/1.1, eight concurrent children, one for each
  connection. Since 0.67.0 a connection takes up to 1000 requests one after the
  other and waits 20 seconds for the next. When a new connection finds no place,
  the longest waiting one has to go, never one that works. Every refused or
  unusual request ends its connection. The session is checked for each request.
  12-second deadline for a request, 8 KiB headers and 256-byte bodies. GET
  serves only /, /app.js, /style.css and /theme.js. A file may take 90 seconds
  while every 4 KiB of it move within 12, and goes out as gzip. Since 0.61.0 the
  package holds no other copy. Answers of the API are never compressed. POST requires exact authority and
  HTTPS origin, octet-stream type and an explicit length. The listener rejects
  duplicate fields, forwarding headers, transfer encoding and arbitrary paths.
  It shares the C panel request function with the original CGI. No execution
  of CGI programs or interpretation of environment variables on the TLS path.
* Login establishes a Secure HttpOnly SameSite=Strict cookie and a separate
  CSRF token. Reads and logout require both. The normal server offers no mutation, setup, recovery,
  portal, billing write or general-purpose file API. Service failure clears
  displayed records and requires fresh authentication.

### Staying signed in on a trusted device

"Stay signed in on this device" is part of the panel with billing and not ticked by default. After the password was
accepted, `POST /api/stay` hands out a second cookie, `__Secure-kahaf-stay`, and
`POST /api/resume` exchanges it for a new session and a new cookie.

* The cookie is Secure, HttpOnly, SameSite=Strict and has the path `/api/resume`,
  so no other request carries it. The page only remembers that there is one.
* It holds a date, 16 random bytes and an HMAC-SHA256 seal over both. The key of
  the seal is the password verifier. Nothing is stored on the router, so it
  survives a restart, and a new admin password ends every cookie at once.
* It is valid for 30 days and each use gives out a new one. Without a set clock
  (STATUS_CLOCK) the router neither gives one out nor accepts one.
* There is still one session at a time. The usual end after half an hour without
  use stays, and the page then opens a new session when somebody looks at it.
* "Sign out" deletes the cookie of that browser. A copy that somebody took out of
  the browser before, or a lost phone, is only locked out by a new password.
* An older cookie is not refused after its renewal, because an answer can get
  lost on the way. A wrong cookie neither ends a session nor counts as a wrong
  password: 256 bits cannot be guessed.

### Counts for the owner's app

Since 0.58.0, for the [Android app](../mobile/README.md). A browser never asks for it.

* `POST /api/watch` needs a session and gives out a key: a date 180 days ahead, 16
  random bytes and an HMAC-SHA256 seal with the password verifier. The seal is made
  for this use only, so a key never opens a session and a cookie never works as a
  key. Nothing is stored, and a new admin password ends every key.
* `POST /api/alerts` takes the key in its body and no cookie. It answers with the
  day, how many customers are expired and in grace, how many of them since
  yesterday, the state of the internet line and one mark of four bytes for each
  unregistered device, 32 at most. Since 0.59.0 also how many customers say that
  they have paid, and when the newest of them said so. No name, phone number, amount or MAC address is
  in it. A mark is sealed too, so it only says "the same device as before".
* The answer changes nothing: no session is taken, renewed or ended by it.
* Without a set clock there is no answer. A wrong key gets 403 and does not count
  as a wrong password: 256 bits cannot be guessed.

Private operations 80 and 81, policy/watch.c and native/panel/watch.h. Test: `tests/live_panel.sh app`.

See [browser enrollment](ENROLLMENT.md) for the separately launched one-use mode.

## Certificates: validity and renewal
`/etc/init.d/kahaf-renewal` runs `/usr/libexec/rpcd/kahaf renewal` while main.enabled and main.https are 1. It looks every six hours. When less than 45 days are left it writes a new key and certificate for the same address, in a folder of its own, saves them to the disk and swaps the folders in one step. Then it restarts the listener, not the router. It covers /etc/kahaf/tls and, with main.remote, /etc/kahaf/remote/tls, which LuCI from outside shares. It waits while the clock is not set by a time service or a password window is open. A failure keeps the old pair, goes to the system log and to the LuCI page, and is tried again after an hour. `main.renewed` holds the time of the last automatic renewal. Keys never leave the router except inside a backup that the owner makes in LuCI.

A certificate without an end does not exist. New ones last 820 days, by these rules, read on 2026-12-24:
- Apple accepts at most 825 days for any server certificate, also a private one: https://support.apple.com/103769. Its limit of 398 days is only for the public authorities that come with the device: https://support.apple.com/102028.
- Chrome limits the lifetime only for public authorities, not for those that a person added: https://chromium.googlesource.com/chromium/src/+/HEAD/net/docs/certificate_lifetimes.md. A test with 3650 days in Chrome and Firefox and with 825 in Safari: https://www.michalspacek.com/validity-period-of-https-certificates-issued-from-a-user-added-ca-is-essentially-2-years.
- No browser documents a limit of its own for a certificate that signed itself. It is not trusted anyway, and the person continues past the warning.

Warnings stay as long as the certificate signs itself. Chrome forgets the permission after one week and ties it to the fingerprint of the certificate: https://chromium.googlesource.com/chromium/src/+/52a28110827a3262670e05bd42bbf0c56cb26e85/components/security_interstitials/content/stateful_ssl_host_state_delegate.cc. So keeping the same key at a renewal would not save a single warning there. An authority of the owner's own, installed once on the owner's devices, ends them, also across renewals.

## The owner's own authority
Since 0.46.0, off until the owner presses "Stop the warnings" in line 7 of the LuCI page. The helper methods are `trust` and `distrust`.

- /etc/kahaf/ca holds its key and certificate, both private to the account kahaf, written and swapped like the others. P-256, 7300 days, no further authority below it.
- Its name constraints permit the address of the panel at home and the one in the tunnel, each as a single address, and as DNS name only kahaf.invalid, which cannot exist. Without the DNS part every name would be free. Chrome and Edge check these limits for installed authorities since version 112: https://learn.microsoft.com/en-us/deployedge/microsoft-edge-policies/enforcelocalanchorconstraintsenabled. tests/authority_browser.py proves it with a real Chrome and forged certificates for another address and for a name. Apple documents no such check. The extension is not marked critical, so a client that does not know it still accepts the file.
- Every new pair, by button or by the automatic renewal, is signed with it when it covers the address and lasts longer. Otherwise the pair signs itself: a browser lets the owner pass an unknown signer, but not a broken limit. A new address needs a new file.
- The panel gives the certificate to everybody who reaches it, as /kahaf-ca.crt. It is public. The key is never served, logged or shown. A backup made by LuCI holds it, like the keys of the panel, because an upgrade with "Keep settings" uses the same list. The encrypted backup of the panel does not hold it.
- Safari on the iPhone needs two steps, the profile and Settings, General, About, Certificate Trust Settings: https://support.apple.com/102390. Some versions of iOS 18 did not offer the second one, fixed by Apple in 18.2: https://developer.apple.com/forums/thread/764673. Android shows "Network may be monitored" afterwards: https://docs.samsungknox.com/admin/knox-platform-for-enterprise/kbas/kba-115013363628/. Firefox has a list of its own.

Rollback: "Turn off", then delete "Kahaf router" on the devices. An older package ignores the folder and signs its next pair by itself.

## Test and rollback

Use the disposable Ubuntu Actions runner specified in .github/workflows/sdk.yml.
Run bash openwrt/sdk.sh there. The harness requires Chrome, Playwright, sudo
unshare, iproute2, ping and TAP devices. A new network namespace must have
only loopback before setup. Its two TAP links connect the runner to a generic
ARM64 OpenWrt guest with no external route or persistent drives. Privileges
are dropped before QEMU and Chrome start. Only the guest ramdisk contains
the test state and disposable key. Never publish the ramdisk or lab directory.

The management test verifies certificate trust and IP using a temporary CA
file. Chrome pins the corresponding public key for this lab. A customer source
has a separate route to the exact management address. Require successful
ICMP from that source plus failed TCP to both guest addresses. The browser
keeps its session across a forced worker crash, must discard stale cards,
logs in again, reads a device, logs out and checks stopped-service behavior.
Check the final database hash and guest completion marker. Separate Linux
namespace tests cover the two address families and immediate listener restart.

Reproduce failures on the pinned guest and inspect the filogic job console,
never a live router. Discard the namespace, ramdisk and temporary state after
each run. Reverting the branch to PR #12 removes the TLS daemon and leaves
the v2 database unchanged. No physical deployment or rollback is part of CI.
