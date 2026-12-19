#!/bin/sh
# SPDX-License-Identifier: LGPL-2.1-or-later
#
# The same program (driver.c, mb5_dump.c) built with libmusicbrainz5 and
# with libmusicbz, each given the answers recorded in tests/data from a
# local server (server.py), in the format it asks for; their dumps
# compared (classify.py --check). Needs libmusicbrainz5's headers and
# library, and libmusicbz built in BUILD_DIR (shared).
#
#   tests/compare/compare.sh BUILD_DIR [OUT_DIR]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
build=$(cd "$1" && pwd)
out=${2:-$build/compare}
mkdir -p "$out"
cc=${CC:-cc}
port=${PORT:-18765}

python3 "$top/gen/generate.py" mb5_dump.c "$out/mb5_dump.c"
$cc -std=c11 -O1 -g -DMB5_DUMP_LIBMUSICBRAINZ5 "$here/driver.c" "$out/mb5_dump.c" \
    $(pkg-config --cflags --libs libmusicbrainz5) -o "$out/drv_mb5"
$cc -std=c11 -O1 -g -I"$top/include" -I"$build/include" "$here/driver.c" \
    "$out/mb5_dump.c" -L"$build/src" -lmusicbz -o "$out/drv_mbz"

python3 "$here/server.py" "$port" "$top/tests/data" 2>"$out/server.log" &
server=$!
trap 'kill $server' EXIT
sleep 1

status=0
run() {
    name=$1
    shift
    LD_LIBRARY_PATH="$build/src" "$out/drv_mbz" "$port" "$@" >"$out/$name.mbz"
    "$out/drv_mb5" "$port" "$@" >"$out/$name.mb5"
    if python3 "$here/classify.py" --check "$out/$name.mb5" "$out/$name.mbz"; then
        echo "$name: the same, but for what the JSON makes"
    else
        echo "$name: differs" >&2
        status=1
    fi
}
run disc discid I5l9cCSFccLKFEKS.7wqSZAorPU- inc "artist-credits labels recordings release-groups"
run release release 8e061dc4-790e-4587-ba53-011e7852f88d inc "artists labels recordings release-groups url-rels discids artist-credits"
run artist artist 5b11f4ce-a62d-471e-81fc-a69a8278c7da inc "aliases tags ratings release-groups"
run recording recording 5fb524f1-8cc8-4c04-a921-e34c0a911ea7 inc "isrcs artist-credits releases work-rels artist-rels tags ratings"
run label label 0fadc2ce-f7de-4e27-bbe6-612b317e716b inc aliases
run releasegroup release-group 1b022e01-4da6-387b-8658-8678046e4cef inc "artist-credits releases tags ratings"
run notfound discid xxxxxxxxxxxxxxxxxxxxxxxxxxx-
exit $status
