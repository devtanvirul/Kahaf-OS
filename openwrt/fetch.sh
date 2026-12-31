#!/usr/bin/env bash
# fetch.sh ADDRESS FILE [MINUTES]: a download that goes on where it stopped.
# A connection that has become slow is replaced by a new one. The caller
# compares the SHA-256 of the file: only that decides what is used.
set -euo pipefail
end=$((SECONDS+60*${3:-5})) refused=0
while ((SECONDS<end)); do
    rc=0
    curl -fsSL --http1.1 -C - --connect-timeout 20 --speed-limit 200000 --speed-time 30 \
        --max-time $((end-SECONDS)) "$1" -o "$2" || rc=$?
    case $rc in
        0) exit 0 ;;
        22) echo "The server refuses $1" >&2; ((++refused<5)) || exit 1 ;;
        *) echo "$(stat -c %s "$2" 2>/dev/null || echo 0) bytes so far" >&2 ;;
    esac
    sleep 3
done
exit 1
