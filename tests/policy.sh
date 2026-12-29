#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  -DMODE_LAB backend/{billing,storage,registry}.c policy/{usage,rollup,collector,scheduler,usage_store}.c tests/policy/snapshot.c \
  "${SQLITE_LIB:--lsqlite3}" -o "$tmp/fixture"
"$tmp/fixture" "$tmp/lab.db" "$tmp/usage.db" >"$tmp/records"
echo "PASS registry decisions, final grace day, expiry, payment and reopen"
if [[ ${1:-} == --records-only ]]; then cat "$tmp/records"; exit 0; fi
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 \
  backend/{billing,storage,registry,snapshot,impact}.c policy/{pair,history,usage,rollup,collector,scheduler,usage_store}.c \
  tests/policy/full.c -Wl,--wrap=renameat2 "${SQLITE_LIB:--lsqlite3}" -o "$tmp/full"
mkdir -m 700 "$tmp/bounded"
sudo unshare --mount --propagation private -- bash tests/policy/full.sh "$tmp"
sha256sum "$tmp/lab.db" "$tmp/usage.db" >"$tmp/before"
sudo unshare --net -- bash tests/policy/forward.sh "$tmp/records"
sha256sum --check "$tmp/before"
"$tmp/fixture" "$tmp/lab.db" --reopen >"$tmp/reopened"
grep '^renewed ' "$tmp/records" | cmp - "$tmp/reopened"
echo "PASS mode transitions retained billing, usage and reopened registry decisions"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  backend/{billing,storage,registry}.c policy/{rates,epoch6,shaping,shape_timer,source,leases,ownership6}.c tests/policy/shaping.c \
  "${SQLITE_LIB:--lsqlite3}" -o "$tmp/shape"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  backend/{billing,storage,registry}.c policy/{rates,epoch6,shaping,leases,ownership6}.c tests/policy/epoch6.c \
  "${SQLITE_LIB:--lsqlite3}" -o "$tmp/epoch6"
"$tmp/epoch6" "$tmp/epochs.db"
"$tmp/shape" "$tmp/shape.db" "$tmp/high" "$tmp/low" "$tmp/classifier" "$tmp/refreshed" "$tmp/replacement" "$tmp/expiry" "$tmp/survivors" "$tmp/reuse" "$tmp/reassigned" "$tmp/prior" "$tmp/owner-old" "$tmp/owner-new" >"$tmp/batch"
mkdir -m 700 "$tmp/portal"
for source in policy/portal_worker.c policy/portal_publish.c tests/policy/portal_fixture.c; do
  "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
    backend/{billing,storage,registry}.c policy/{leases,portal,portal_page,portal_settings,payment_note,payqr,claims,words}.c \
    "$source" "${SQLITE_LIB:--lsqlite3}" -o "$tmp/portal/$(basename "$source" .c)"
done
(cd "$tmp/portal" && ./portal_fixture)
(cd "$tmp/portal" && python3 -I "$OLDPWD/tests/policy/portal_pipe.py")
(cd "$tmp/portal" && python3 -I "$OLDPWD/tests/policy/portal_publication.py")
# Compile the real writer and disposable credential initializer for the HTTP lab.
common=(-std=c11 -O2 -Wall -Wextra -Werror -pedantic
        backend/{billing,storage,registry,admin}.c native/credentials.c)
"${CC:-cc}" "${common[@]}" tests/policy/portal_admin.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/portal_admin_init"
"${CC:-cc}" "${common[@]}" -DPAYMENT_WRITER_LAB native/service.c backend/{snapshot,impact}.c \
    policy/{usage,rollup,collector,scheduler,usage_store,report,pages,report_service,payment,payment_worker,collection,payment_note,customer_review,rates,portal_page,portal_settings,payqr,claims,words}.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/portal_admin_writer"
"${CC:-cc}" "${common[@]}" native/service.c policy/{mode_service,mode_control}.c tests/policy/mode_driver.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/mode-driver"
mkdir -m 700 "$tmp/mode-state" "$tmp/mode-run" "$tmp/controls"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 1 \
    -subj /CN=lab -addext 'subjectAltName=IP:127.0.0.1' \
    -keyout "$tmp/controls/server.key" -out "$tmp/controls/server.crt"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 -Inative \
    -DPANEL_LIBRARY -DPANEL_REPORT_LAB -DPANEL_MODE_LAB -DRUNTIME="\"$tmp/mode-run\"" \
    -DTLS_DIR="\"$tmp/controls/\"" -DASSETS="\"$tmp/controls/\"" \
    native/panel/{adapter,https,enroll}.c native/management.c -lssl -lcrypto -o "$tmp/controls/controls"
cp tests/policy/portal_admin.py "$tmp/"
cp "$tmp/portal/portal_publish" "$tmp/"
sudo unshare --net -- bash tests/policy/shape_net.sh "$tmp"
