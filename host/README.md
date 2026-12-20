# Phase 5C · host-only HTTPS evaluation

The Python standard library serves a small private read UI on IPv4 loopback only. The [separate native worker](../native/README.md) calls the Phase 5A C API, serializes access under one worker lock and opens an existing v2 SQLite file read-only. No WAN, LAN, customer portal, forwarding, mutation endpoints, firmware or changes to the frozen emulator. This host harness is not intended to ship on OpenWrt.

## Reproduce with synthetic data
On Linux use Python 3.12, zoneinfo data, GCC, libsqlite3-dev, libssl-dev, openssl, Chrome and the Python Playwright version in checks.yml. Run `bash tests/https.sh` from repo root. It builds the C worker and a synthetic fixture, generates a temporary TLS certificate and random credentials, launches on an ephemeral loopback port and removes the temporary directory. HTTP tests trust the generated certificate and validate the IP. Only the disposable browser context ignores self-signed certificate errors. Never disable validation for a deployed UI.

## Fresh host setup
Use [the explicit first setup flow](../native/SETUP.md) for a new empty database. The normal administrative endpoints below remain separate from setup. The host accepts only 127.0.0.1 through a C socket bound to lo.

## Private lab operation for existing databases
Use `bash host/build.sh`. Keep a private 0700 directory outside the repository containing a synthetic v2 billing.db, a trusted certificate server.crt valid for 127.0.0.1 and owner-only server.key. Use `python3 host/server.py init DIRECTORY` to prompt twice and create a 0600 admin.verifier containing salt and digest. The worker and offline credential commands share an exclusive file lock. Use `python3 host/server.py serve DIRECTORY` and visit the printed URL in the same machine's browser. Stop the worker before `python3 host/server.py rotate DIRECTORY`. If the verifier is missing or damaged, the directory owner may run `python3 host/server.py recover DIRECTORY` while offline. This resets the admin password without touching the billing database. Rotation replaces the verifier atomically. Filesystem ownership authorizes this offline operation. Restart invalidates all sessions. Never reuse real credentials in this harness or forward the port.

## Protocol
GET only serves the fixed page, stylesheet and script. POST JSON under /api requires exact origin and host. Login takes password, returns an in-memory CSRF value and sets a Secure HttpOnly SameSite=Strict session cookie. Other routes require both cookie and X-Kahaf-CSRF. Customers accepts after, devices accepts owner and after, logout takes an empty object. Use lowercase route names and decimal string IDs starting at cursor "0". A null response ends iteration. Only one admin session is active. Responses are no-store. No request logging. Dates use Asia/Dhaka. See backend/ADMIN.md for credential and expiration parameters.

## Limits
Host-only tests cover origin rejection, TLS, cookies, CSRF, rotation, read isolation, real browser login, Bengali rendering and unchanged database. Loopback applications share a host trust boundary. No hostile local process isolation, hardware exposure test, durable throttling or authenticated mutation audit. Resource limits and HTTP parsing must be reviewed in the target adapter. Do not enable the host server for other interfaces. Stop the worker and remove the isolated lab directory to discard this experiment. No migration is needed.
