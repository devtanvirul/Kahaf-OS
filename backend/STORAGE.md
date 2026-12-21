# Billing persistence on Linux
Build the two C sources with SQLite >= 3.37 (STRICT tables, foreign keys enabled). Run `bash tests/storage.sh` with libsqlite3-dev installed. No daemon or network listener. Never use real customer files in tests.

## Lifecycle
- Provision once using store_open(path,true,&db) on an empty private file. This transaction installs schema v1, application ID 1262572358 and user_version 1. No automatic downgrade or deletion. Use false on every subsequent boot. Refuse missing, uninitialized, foreign, corrupt (quick_check), orphaned or unsupported databases. A failed open requires investigation. Never silently initialize a replacement. Integrity checks cannot detect every plausible data change.
- Use a trusted persistent local directory with restricted permissions and room for journal growth. Verify the OpenWrt writable mount before starting. Never use /tmp or a RAM disk. One connection per worker, no enclosing transaction. Close with sqlite3_close. On DB_ERROR discard the handle, reopen and reconcile before retrying with the same request. Never acknowledge a failed write.
- store_create establishes revision zero. store_latest reads the current Entry. store_apply requires expected revision, monotonically increasing request per account, trusted business day and operation. IDs and requests are 1 through INT64_MAX. PAY and CORRECT use total replacement amounts in taka. UNDO takes zero and AUTO. The caller must retain the request across retries. REPLAY includes older sequences and does not prove that payload was paid. Reconcile against ledger (id,request). STALE requires refresh.
- BEGIN IMMEDIATE serializes writers with a 2 second busy timeout. Each insert records event and resulting snapshot together. op codes 0/1/2/3 are initial/pay/correct/undo. Basis 0/1 is AUTO/PAID_END. Never renumber without migration. Base revision links to the original pre-payment state across corrections. Only the latest payment or correction is reversible. Do not sum all event amounts as revenue. No pruning yet.
- DELETE journal and synchronous EXTRA rely on functioning filesystem sync and storage hardware. Rollback journals are part of recovery. Do not remove them. No factory-reset, reflash or media-failure protection. Add verified backups before deployment.

## Evidence
Each test uses a disposable file. Reject a commit, kill the writer at the commit hook and after success, force dirty pages out before abrupt exit, reopen, verify receipt and retry. Exercise stale requests, invalid corrections, time reversal, chained corrections and undo. Race eight processes. Cap page count to cause a write failure, reopen and retry. Reject missing files, unknown versions and broken headers. Actual router power cuts, flash wear and recovery remain lab work.

For v2 see [REGISTRY.md](REGISTRY.md). Use ENROLL instead of store_create after upgrade. Policy events use op 4.

## Reviewed plan and access changes
In v2 the reviewed plan writer appends op 4 against the active profile version and ledger revision under BEGIN IMMEDIATE. The snapshot takes credit from SQLite. Changing the end resets the anchor to its calendar day, keeping the end preserves the existing anchor. A policy event has no receipt value and does not reverse payments. Undo and correction cannot cross this event.
