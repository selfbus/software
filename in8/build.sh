#!/bin/bash
# Baut die in8-Firmware inklusive lib_lpc922 aus dem Quelltext.
#
#   ./build.sh [TYPE ...]        z.B. ./build.sh 0x0E 0x11   (ohne Angabe: alle Typen)
#
# Compiler: SDCC aus PATH, oder per SDCC_DIR=<Verzeichnis mit bin/sdcc>.
# Empfohlen ist SDCC 3.1.0 (wie bei den bisherigen Releases); mit SDCC 4.x wird
# der Code ca. 20 % groesser, die 2TE-Varianten passen dann nicht.
#
# Gebaut wird OHNE --stack-auto. Die lib wird dazu mit den Schaltern aus
# lib_lpc922/fb_lpc922.h (LIB_...) mitkompiliert; die vorgebaute fb_lpc922.lib
# passt deshalb nicht zu dieser Firmware.
#
# Ergebnis: build/in8_<TYPE>.hex. Code darf bis 0x1CFF reichen (sonst Linkerfehler): die
# userram-Seite 0x1C00 wird im Betrieb nicht beschrieben, die Kalibrierung (trimsave 0x1CFF)
# ist ab 3.14 entfernt. Mit Terminal (#define terminal) CODESIZE=0x1CC0 verwenden.

set -e
cd "$(dirname "$0")"
ROOT=$(cd .. && pwd)

if [ -n "$SDCC_DIR" ]; then
	export PATH="$SDCC_DIR/bin:$PATH"
	export SDCC_HOME="$SDCC_DIR"
fi
command -v sdcc >/dev/null || { echo "sdcc nicht gefunden (SDCC_DIR setzen?)"; exit 1; }
sdcc --version | head -1

TYPES=${*:-"0x0E 0x0F 0x10 0x11 0x12 0x13"}

LIBOPTS="-DLIB_NO_ADC_RESPONSE -DLIB_OBJVAL_16BIT -DLIB_NO_STACK_AUTO -DLIB_SENDGA_TABLE"
COMMON="--model-small --iram-size 256 --xram-size 0 --data-loc 0x20"
OPT="--opt-code-size --no-xinit-opt --fomit-frame-pointer"

for T in $TYPES; do
	OUT=build/$T
	rm -rf "$OUT"; mkdir -p "$OUT"
	CF="$COMMON $OPT $LIBOPTS -I$ROOT/lib_lpc922 -DTYPE=$T"
	RELS=""
	SRCS="$ROOT/in8/fb_in8.c $ROOT/in8/fb_app_in8.c $ROOT/lib_lpc922/fb_lpc922.c $ROOT/com/watchdog.c"
	case $((T)) in 15|18) SRCS="$SRCS $ROOT/in8/spi.c";; esac	# 2TE mit Schieberegister
	for S in $SRCS; do
		R=$OUT/$(basename "$S" .c).rel
		sdcc -c $CF -o "$R" "$S"
		RELS="$RELS $R"
	done
	sdcc $COMMON $OPT --code-size ${CODESIZE:-0x1D00} -o "$OUT/in8.ihx" $RELS
	packihx "$OUT/in8.ihx" > "build/in8_$T.hex" 2>/dev/null || cp "$OUT/in8.ihx" "build/in8_$T.hex"
	printf "TYPE %-5s %s\n" "$T" "$(grep -E 'ROM/EPROM/FLASH' "$OUT/in8.mem" | tr -s ' ')"
done
