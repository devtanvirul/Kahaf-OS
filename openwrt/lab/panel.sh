# Sourced only by the disposable guest. Never trace request or response data.
export HTTPS=on SERVER_PORT=8443 SERVER_ADDR=127.0.0.1 REMOTE_ADDR=127.0.0.1
export HTTP_HOST=127.0.0.1:8443 HTTP_ORIGIN=https://127.0.0.1:8443
export REQUEST_METHOD=POST CONTENT_TYPE=application/octet-stream
call_panel() {
    result="$(printf '%s' "$2" | REQUEST_URI="/api/$1" CONTENT_LENGTH="${#2}" /probe panel)" || fail adapter
    case "$result" in
        "Status: $3 "*) ;;
        *) fail "unexpected_$1_status_expected_$3" ;;
    esac
}
panel_reads() {
    call_panel login "$(cat /lab-password)" 200
    HTTP_COOKIE="$(printf '%s\n' "$result" | sed -n 's/^Set-Cookie: \([^;]*\);.*/\1/p')"
    HTTP_X_KAHAF_CSRF="$(printf '%s\n' "$result" | sed -n 's/^{"csrf":"\([a-f0-9]*\)"}$/\1/p')"
    export HTTP_COOKIE HTTP_X_KAHAF_CSRF
    [ "${#HTTP_X_KAHAF_CSRF}" = 64 ] || fail csrf
    call_panel customers 0 200
    case "$result" in *'"id":"1"'*'"fee":"500"'*'নাদিয়া'*) ;; *) fail customer ;; esac
    call_panel customers 1 200
    case "$result" in *'"id":"9007199254740993"'*) ;; *) fail precision ;; esac
    call_panel devices 1,0 200
    case "$result" in *'"mac":"02AB00000011"'*) ;; *) fail device ;; esac
    call_panel devices 1,11 200
    case "$result" in *null) ;; *) fail end ;; esac
    call_panel devices 0,0 400
    echo "KAHAF_PANEL_READS pid=$running"
}
