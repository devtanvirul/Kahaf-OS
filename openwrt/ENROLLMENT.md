# Private browser enrollment and recovery · 08a.6

The 0.6.0-r1 APK adds an explicit temporary mode to the native management
HTTPS process. The regular login service, read protocol, customer data model
and approved v7.3 reference stay unchanged. This is a lab checkpoint.

## Launcher in the package

Since 0.23.0 the package has the launcher: `setup/main.c`, installed as the rpcd
plugin `/usr/libexec/rpcd/kahaf` and used by the LuCI page Services → Kahaf OS.

* rpcd checks the LuCI session and the access group `kahaf-setup` before every
  call. The methods are `status`, `certificate`, `renew`, `password`, `recover`
  and `cancel`, those of the way from outside (docs/REMOTE-ACCESS.md), and
  `trust` and `distrust` (HTTPS.md). None takes an argument. Networks and address come from UCI and
  must exist on the router at that moment.
* It requires a clock set by a time service, a valid certificate for the chosen
  address, and a missing (`password`) or existing (`recover`) store.
* One window at a time, by a file lock that ends with the process. The normal
  services stop first and are started again afterwards, whatever happened. After
  a power cut the UCI options decide, as at every boot.
* The code is in the answer to LuCI only: not in a file, a log or an argument
  list. The listener runs as `kahaf`, without extra groups or open files.
* The owner compares the SHA-256 fingerprint shown in LuCI with the one in the
  browser's certificate details. LuCI is the independent channel here. It is as
  private as the owner's connection to LuCI, see SETUP-HTTP in BUGS.md.

Tests: `bash tests/setup_page.sh` (root, network namespace) and the LUCI stage of
[the clean-install lab](INSTALL.md). To go back, install 0.22.0. The store,
password and certificate stay valid.

## Browser flow

The page explains what happens before each action. Enter the private
code, select **Continue**, choose a password and confirm it. The first
button only checks the code format. The server verifies the code when the
owner submits both inputs over TLS. After success **Open the sign-in page**
checks that the normal login page is available before navigating. A fresh
login is required. Closing the page clears the form. Never send a password,
private key or enrollment code to GitHub, chat or customer devices.

## Authority and trust

* A trusted private launcher must first verify the local clock, provision the
  TLS identity, stop the normal listener and worker, and choose either setup
  or recovery. Neither web requests, missing files, UCI changes nor a normal
  boot activate this mode. There is no automatic restart for enrollment.
* The launcher invokes the dedicated non-root HTTPS process with the existing
  management device, distinct customer device, private IP and a final argument
  of setup or recover. It supplies a fresh random 128-bit grant through a pipe,
  encoded as exactly 32 lowercase hex characters, then closes the pipe. Never
  reuse a code on restart. Do not put secrets in arguments, URLs or logs.
* The guest test generates disposable grants on the isolated runner and passes
  each to one launch. It gets the public leaf independently from the guest
  console. It checks rejection of default trust and of the previous leaf, then
  validates the current IP certificate and pins its public key in lab Chrome.
  This does not deliver a trusted first contact to a physical owner. A verified
  independent channel for the current certificate and code remains required.
  Never accept a live browser warning or assume a shared LAN is private.
* The five-minute CLOCK_MONOTONIC window and five failed attempts are shared
  by all request children. The first matching request consumes the grant
  before writing. A failed or interrupted write requires operator review and a
  fresh launch. The listener exits after use, expiry or exhaustion. A new
  launch has its own counter. Keep the launcher private.
* Both modes use the existing device and address bind on TCP 8443. Exact Host,
  Origin, framing and content type checks apply. Only the selected endpoint
  accepts POST with the grant in X-Kahaf-Code and a 6–256 byte password as
  the body. No cookies are issued. Normal HTTPS rejects both enrollment paths.
* First setup uses the existing locked, atomic no-replace bootstrap. Recovery
  requires an existing private verifier and a readable Kahaf v2 database. The
  worker obtains the state lock and replaces only the verifier. A missing or
  damaged store requires offline investigation. A customer cannot initiate
  recovery through the portal. No credential or network setting is inferred.

## Tests and rollback

Follow [the clean-install lab](INSTALL.md). Check both the fresh and upgraded
guests. Require the two Chrome flows, wrong-code denial, old password denial,
unchanged database after recovery, customer isolation and service removal.
The independent Filogic job retains the staged crash test. Run bash
tests/native.sh for both release and sanitizer coverage. The native suite
includes a six-process race, expiration, failure consumption, invalid state
and suppression of concurrent recovery while a worker holds the lock.

Discard all temporary state after testing. To remove this experimental path
revert to PR #14 on a development branch. Reverting code does not restore an
old password. Preserve the current verifier and database together. Real
enrollment, certificate distribution, flash durability, physical recovery
and hardware approval remain open. Keep WAN, LAN4 and AX12 untouched.
