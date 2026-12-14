#!/bin/bash
# Baut die out-Firmware inklusive lib_lpc922 aus dem Quelltext.
#
#   ./build.sh [VARIANTE ...]     z.B. ./build.sh out8_h   (ohne Angabe: alle Varianten)
#
# Compiler: SDCC aus PATH, oder per SDCC_DIR=<Verzeichnis mit bin/sdcc>.
# Empfohlen ist SDCC 3.1.0 (wie bei den bisherigen Releases).
#
# Die lib wird mit LIB_SENDGA_TABLE mitkompiliert (Sende-GA = erste Zuordnung des
# Objekts in der Assoziationstabelle); die vorgebaute fb_lpc922.lib kann das nicht.
#
# Ergebnis: build/<VARIANTE>.hex, Code muss unter 0x1C80 liegen (userram: Ringspeicher 0x1C80, phisave 0x1CC0).

set -e
cd "$(dirname "$0")"
ROOT=$(cd .. && pwd)

if [ -n "$SDCC_DIR" ]; then
	export PATH="$SDCC_DIR/bin:$PATH"
	export SDCC_HOME="$SDCC_DIR"
fi
command -v sdcc >/dev/null || { echo "sdcc nicht gefunden (SDCC_DIR setzen?)"; exit 1; }
sdcc --version | head -1

declare -A DEFS=(
	[out8]="-DMAX_PORTS_8"
	[out8_h]="-DMAX_PORTS_8 -DHAND"
	[out8_z]="-DMAX_PORTS_8 -Dzeroswitch"
	[out8_h_z]="-DMAX_PORTS_8 -DHAND -Dzeroswitch"
	[out8_BISTAB]="-DMAX_PORTS_8 -DSPIBISTAB"
	[out4]="-DMAX_PORTS_4"
	[out4_h]="-DMAX_PORTS_4 -DHAND"
	[out4_z]="-DMAX_PORTS_4 -Dzeroswitch"
	[out4_IO_BISTAB]="-DMAX_PORTS_4 -DIO_BISTAB"
)
VARIANTS=${*:-"out8 out8_h out8_z out8_h_z out8_BISTAB out4 out4_h out4_z out4_IO_BISTAB"}

COMMON="--stack-auto --model-small --opt-code-size"
LIBOPTS="-DLIB_SENDGA_TABLE"

for V in $VARIANTS; do
	[ -n "${DEFS[$V]}" ] || { echo "unbekannte Variante: $V"; exit 1; }
	OUT=build/$V
	rm -rf "$OUT"; mkdir -p "$OUT"
	CF="$COMMON $LIBOPTS ${DEFS[$V]} -I$ROOT/lib_lpc922 -I$ROOT/com"
	RELS=""
	for S in "$ROOT/out/fb_out.c" "$ROOT/out/fb_app_out.c" "$ROOT/lib_lpc922/fb_lpc922.c" "$ROOT/com/watchdog.c"; do
		R=$OUT/$(basename "$S" .c).rel
		sdcc -c $CF -o "$R" "$S"
		RELS="$RELS $R"
	done
	sdcc $COMMON --code-size ${CODESIZE:-0x1C80} --xram-size 0 -o "$OUT/out.ihx" $RELS
	packihx "$OUT/out.ihx" > "build/$V.hex" 2>/dev/null || cp "$OUT/out.ihx" "build/$V.hex"
	printf "%-15s %s  %s\n" "$V" "$(grep -E 'ROM/EPROM/FLASH' "$OUT/out.mem" | tr -s ' ')" "$(grep -oE '[0-9]+ bytes available' "$OUT/out.mem")"
done
