#!/bin/sh
# regress-cmp.sh REF BIN ASSETS [extra rally options...]: run regress.sh into
# a fresh directory and require every file to equal REF's byte for byte.
REF=$1; BIN=$2; ASSETS=$3; shift 3
OUT=$(mktemp -d "${TMPDIR:-/tmp}/regress.XXXXXX")
"$(dirname "$0")/regress.sh" "$BIN" "$ASSETS" "$OUT" "$@" || exit 1
rc=0
for f in menu.ppm race_400.ppm race_1500.ppm dump.bin; do
    if cmp -s "$REF/$f" "$OUT/$f"; then echo "same: $f"; else echo "DIFFERS: $f"; rc=1; fi
done
[ $rc = 0 ] && rm -rf "$OUT" && echo "regress-cmp: identical"
exit $rc
