#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for mode in release sanitized; do
    if [[ ${1:-} == --browser && $mode == sanitized ]]; then break; fi
    flags=(-O2)
    if [[ $mode == sanitized ]]; then
        flags=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
    fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" tests/policy/report_codec.c -o "$tmp/codec"
    "$tmp/codec"
    common=(-std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}"
            backend/{billing,storage,registry,admin}.c native/credentials.c
            policy/{usage,rollup,collector,scheduler,usage_store,report,pages,report_service}.c)
    "${CC:-cc}" "${common[@]}" tests/policy/report_service.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/check"
    "${CC:-cc}" "${common[@]}" -DPAIR_OFFLINE_LAB tests/policy/paired_fixture.c policy/{pair,history}.c backend/{snapshot,impact}.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/paired-fixture"
    "${CC:-cc}" "${common[@]}" -DPAIR_REVIEW_LAB native/service.c policy/{report_worker,pair,history}.c backend/{snapshot,impact}.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/worker"
    "${CC:-cc}" "${common[@]}" -DPAYMENT_WRITER_LAB native/service.c backend/{snapshot,impact}.c policy/{payment,payment_worker,collection,payment_note,customer_review,rates,portal_page,portal_settings,payqr,claims,words}.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/writer"
    mkdir -m 700 "$tmp/$mode" "$tmp/$mode/state" "$tmp/$mode/run"
    if [[ ${1:-} == --browser ]]; then
        root="$tmp/$mode"
        for source in policy/portal_worker.c tests/policy/portal_fixture.c; do
            "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -DPORTAL_DELIVERY_TEST \
                backend/{billing,storage,registry}.c policy/{leases,portal,portal_page,portal_settings,payment_note,payqr,claims,words}.c \
                "$source" "${SQLITE_LIB:--lsqlite3}" -o "$root/$(basename "$source" .c)"
        done
        cp host/index.html "$root/"
        cat native/panel/{transport,usage}.js host/{app,reports}.js > "$root/app.js"
        cat host/{style,reports}.css > "$root/style.css"
        "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 -Inative \
            -DPANEL_LIBRARY -DPANEL_REPORT_LAB -DPAIR_REVIEW_LAB -DRUNTIME="\"$root/run\"" \
            -DTLS_DIR="\"$root/\"" -DASSETS="\"$root/\"" native/panel/{adapter,https,enroll}.c \
            native/management.c -lssl -lcrypto -o "$root/report-https"
        mkdir "$root/payment-ui"
        cp "$root/"{index.html,style.css} "$root/payment-ui/"
        # The sample pages of host/preview.js without its button in the customer card.
        { cat "$root/app.js" host/{payments,art,phone}.js; sed '/^async function openPreview/,$d' host/preview.js; } > "$root/payment-ui/app.js"
        mkdir "$root/samples"
        "${CC:-cc}" -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O2 backend/{billing,storage,registry}.c \
            policy/{leases,portal,portal_page,portal_settings,payment_note,payqr,claims,words,samples}.c preview/pages.c \
            "${SQLITE_LIB:--lsqlite3}" -o "$root/samples/pages"
        "$root/samples/pages" "$root/samples" words
        cat host/paired.js >> "$root/app.js"
        "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 -Inative \
            -DPANEL_LIBRARY -DPANEL_REPORT_LAB -DPANEL_PAYMENT_LAB -DRUNTIME="\"$root/run\"" \
            -DTLS_DIR="\"$root/\"" -DASSETS="\"$root/payment-ui/\"" native/panel/{adapter,https,enroll}.c \
            native/management.c -lssl -lcrypto -o "$root/payment-https"
    fi
    PYTHONPATH=host python3 tests/policy/report_service.py "$tmp/$mode" "$tmp/check" "$tmp/worker" "${1:-}"
done
if [[ ${1:-} == --browser ]]; then
    bash tests/policy/mode_panel.sh
fi
