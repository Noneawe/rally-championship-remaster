#!/bin/sh
# regress.sh BIN ASSETS OUT [extra rally options...]
# The before/after check: menu + two race frames + the car record, on a fake
# clock, so two runs of the same binary write the same bytes.
set -e
BIN=$(readlink -f "$1"); ASSETS=$(readlink -f "$2"); OUT=$3; shift 3
HERE=$(dirname "$(readlink -f "$0")")
mkdir -p "$OUT"; OUT=$(readlink -f "$OUT")
cd "$ASSETS"
timeout 120 "$BIN" --assets "$ASSETS" --window 800x600 --no-save --nosound \
    --menu-keys "" --menu-shot "$OUT/menu.ppm" "$@" >"$OUT/menu.log" 2>&1
timeout 300 "$BIN" --assets "$ASSETS" --stage LEVEL33 --window 800x600 \
    --nosound --no-vsync --frame-ms 16 --steps 1600 --exit-at-end \
    --keys "$HERE/regress/keys.txt" --dump "$OUT/dump.bin" \
    --shot 400:"$OUT/race_400.ppm" --shot 1500:"$OUT/race_1500.ppm" \
    "$@" >"$OUT/race.log" 2>&1 || true
for f in menu.ppm race_400.ppm race_1500.ppm dump.bin; do
    [ -s "$OUT/$f" ] || { echo "regress: $f missing (see $OUT/*.log)"; exit 1; }
done
echo "regress: ok -> $OUT"
