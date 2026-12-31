#!/usr/bin/env bash
# Compiles the programs of the router for a browser. Needs emscripten 3.1 or
# later, the OpenSSL headers and the SQLite amalgamation. Not part of any package.
#   build.sh SQLITE_FOLDER OUT_FOLDER
set -euo pipefail
sqlite=$(realpath "${1:?folder with sqlite3.c}")
mkdir -p "${2:?output folder}"
out=$(realpath "$2")
here=$(cd "$(dirname "$0")" && pwd)
rm -rf "$out/pkg" "$out/obj"
mkdir -p "$out/obj"
(cd "$here/../.." && bash openwrt/stage.sh "$out/pkg" >/dev/null)
src=$out/pkg/src
size=${DEMO_OPT:--Os}
# Headers of Linux and OpenSSL come after those of emscripten.
flags=(-std=gnu11 "$size" -ffunction-sections -fdata-sections -Wno-gnu-folding-constant -include "$here/compat.h" -I"$src" -I"$here" -I"$sqlite"
    -idirafter /usr/include -idirafter "/usr/include/$(gcc -print-multiarch)")
[[ -f $out/sqlite3.o ]] || emcc "$size" -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_THREADSAFE=0 -DSQLITE_DEFAULT_FILE_PERMISSIONS=0600 \
    -DSQLITE_OMIT_WAL -DSQLITE_DQS=0 -DSQLITE_ENABLE_COLUMN_METADATA -c "$sqlite/sqlite3.c" -o "$out/sqlite3.o"
units=()
for f in "$src"/backend/*.c "$src"/policy/*.c "$src"/native/{credentials,status}.c "$src"/traffic/{recorder,hours,live,follow}.c \
    "$src"/enforce/decide.c "$src"/portal/{attempts,crowd,http,identity,management}.c; do
    [[ $f == */payment_worker.c ]] || units+=("$f")
done
compile() { emcc "${flags[@]}" -DBILLING_WRITER -DNEARBY_LEASES='"/tmp/dhcp.leases"' -DRUNTIME='"/run"' -I"$src/policy" "$@"; }
n=0
for f in "${units[@]}" "$here"/{shim,helper,writer,phone,scene}.c; do
    name=$(basename "$(dirname "$f")")-$(basename "$f" .c)
    compile -c "$f" -o "$out/obj/$name.o" &
    ((++n % 6)) || wait
done
compile -DPANEL_LIBRARY -DPANEL_BILLING -c "$src/panel/adapter.c" -o "$out/obj/panel-adapter.o" &
for j in $(jobs -p); do wait "$j"; done
wrap=
for name in clock_gettime time adjtimex geteuid getuid getegid getgid stat lstat fstat statvfs flock renameat2 getrandom if_nametoindex if_indextoname \
    socket close connect setsockopt getsockopt send sendto recv recvfrom; do wrap+=",--wrap=$name"; done
emcc "$size" "$out"/obj/*.o "$out/sqlite3.o" -Wl,--gc-sections"$wrap" ${DEMO_LINK:-} \
    -sSINGLE_FILE=1 -sMODULARIZE=1 -sEXPORT_NAME=kahafSystem -sENVIRONMENT=web,node -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 \
    -sFORCE_FILESYSTEM=1 -sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,UTF8ToString,stringToUTF8,lengthBytesUTF8 -sEXPORTED_FUNCTIONS=_malloc,_free \
    --no-entry -o "$out/system.js"
ls -l "$out/system.js"
