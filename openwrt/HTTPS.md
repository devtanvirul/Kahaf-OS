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
* TLS 1.2 or newer, HTTP/1.1, one request per connection, four concurrent
  children, 12-second deadline for a request, 8 KiB headers and 256-byte bodies. GET
  serves only /, /app.js, /style.css and /theme.js. A file may take 90 seconds
  while every 4 KiB of it move within 12, and goes out as gzip when the browser
  accepts that. Answers of the API are never compressed. POST requires exact authority and
  HTTPS origin, octet-stream type and an explicit length. The listener rejects
  duplicate fields, forwarding headers, transfer encoding and arbitrary paths.
  It shares the C panel request function with the original CGI. No execution
  of CGI programs or interpretation of environment variables on the TLS path.
* Login establishes a Secure HttpOnly SameSite=Strict cookie and a separate
  CSRF token. Reads and logout require both. The normal server offers no mutation, setup, recovery,
  portal, billing write or general-purpose file API. Service failure clears
  displayed records and requires fresh authentication.

See [browser enrollment](ENROLLMENT.md) for the separately launched one-use mode.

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
