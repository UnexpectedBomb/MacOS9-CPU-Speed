#!/bin/bash
# build-cpuspeed.sh -- the CPU Speed control panel, in two toolchains, packed by Rez. Written 2026-12-19 (run 47),
# from Keyboard Light's build-kbdlight.sh.
#
#   ./build-cpuspeed.sh          -> build/normal/CPU Speed(.bin)    (type APPC, creator AbCs)
#   ./build-cpuspeed.sh qtest [NN]
#                                -> build/qtest/CPU Speed(.bin)     QEMU's (CS_QTEST: a stand-in for the temperature chip)
#                                NEVER FOR A MAC. NN: the laptop whose chip and limits it plays (55, 56, 57, 64, 65, 67,
#                                68), in build/qtest-NN; without it the PowerBook5,4's
#   ./build-cpuspeed.sh --pack <tested CPU Speed .bin>
#                                -> build/pack/CPU Speed(.bin)      that file's code (its 'INIT' and 'PPC ' 128 and its
#                                data fork), byte for byte, packed again with this cpuspeed.r: nothing is compiled. For a
#                                change to the other resources alone, so that the code stays the code that was tested
#                                (2026-12-26: the description)
#
#   0. the host test     test/run-logic-test.sh: the switch's order, the policy against DynamicPowerStep, mutants (where
#                        it is: the public repository does not have it, since it holds Apple's functions written again);
#                        and irq-audit.py: nothing task-level-only reachable from the ticks or the sleep proc
#   1. PowerPC driver    cpuspeed_resident.pef  (cmake: MakePEF + main -> DoDriverIO), its exports checked
#   2. 68K INIT          cpuspeed_init.flt      (m68k-apple-macos-gcc -Wl,--mac-flat)
#   3. PowerPC panel     cpuspeed_app.pef       (cmake: the application control panel's window, an application)
#   4. Rez               "CPU Speed" (both forks + FinderInfo) and "CPU Speed.bin" (MacBinary); the data fork is
#                        cpuspeed_app.pef, which the 'cfrg' (0) in cpuspeed.r names
#   5. the custom icon   hasCustomIcon set, then check-icon.py (the tools are in scripts/ at the top of the repository)
#   6. what OS 9 shows   check-vers.py: the number alone in Get Info, Extensions Manager and Apple System Profiler;
#                        check-desc.py: the description under Extensions Manager's "Show Item Information"; with --pack
#                        also: the code in the new file is the given file's
# Recovery from a bad panel: hold Shift at start-up (extensions off), then take it out of the Control Panels folder.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
TOOLS="$HERE/../../scripts"
RB="$HOME/Retro68-build"
M68KGCC="$RB/toolchain-m68k/bin/m68k-apple-macos-gcc"
REZ="$RB/toolchain/bin/Rez"
RINC="$RB/toolchain-m68k/m68k-apple-macos/RIncludes"
LIBRETRO_R="$(dirname "$(find "$HOME/Retro68" "$RB" -name Retro68.r 2>/dev/null | head -1)")"
TC="$RB/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake"
EXPCHK="$TOOLS/check-pef-exports.py"

VARIANT="${1:-normal}"
PACK=""
FOLDER="$VARIANT"
case "$VARIANT" in
  normal) DEF="" ;;
  qtest)  MODEL="${2:-54}"
          case "$MODEL" in 54|55|56|57|64|65|67|68) ;; *) echo "qtest: no such laptop: $MODEL"; exit 2 ;; esac
          DEF="-DCS_QTEST -DCS_QTEST_MODEL=$MODEL"
          [ -z "${2:-}" ] || FOLDER="qtest-$2" ;;
  --pack) PACK="${2:?usage: build-cpuspeed.sh --pack <tested CPU Speed .bin>}"; VARIANT="pack"; FOLDER="pack"
          [ -f "$PACK" ] || { echo "FATAL: no such file: $PACK"; exit 1; } ;;
  *) echo "usage: $0 [normal|qtest [NN]|--pack <tested CPU Speed .bin>]"; exit 2 ;;
esac
CFLAGS_ARG="-DCMAKE_C_FLAGS=${DEF:-}"
BD="$HERE/build/$FOLDER"
NAME="CPU Speed"
mkdir -p "$BD"
if [ -n "$PACK" ]; then     # first: the file given may be build/pack's own, which the rm below removes
    python3 -I "$TOOLS/bin-resource.py" "$PACK" "INIT" 128 "$BD/.given.flt"
    python3 -I "$TOOLS/bin-resource.py" "$PACK" "PPC " 128 "$BD/.given.pef"
    python3 -I "$TOOLS/bin-resource.py" "$PACK" --data "$BD/.given.app"
fi
rm -f "$BD/cpuspeed_resident.pef" "$BD/cpuspeed_init.flt" "$BD/cpuspeed_cdev.flt" "$BD/cpuspeed_app.pef" \
      "$BD/$NAME" "$BD/$NAME.bin" "$BD/$NAME.dsk" "$BD/$NAME.rez.bin"

if [ -n "$PACK" ]; then
echo "=== 0 to 3. skipped: the code is that of $PACK ==="
cp "$BD/.given.pef" "$BD/cpuspeed_resident.pef"
cp "$BD/.given.flt" "$BD/cpuspeed_init.flt"
cp "$BD/.given.app" "$BD/cpuspeed_app.pef"
ls -l "$BD/cpuspeed_resident.pef" "$BD/cpuspeed_init.flt" "$BD/cpuspeed_app.pef"
else
echo "=== 0. the host test ==="
if [ -e "$HERE/test/run-logic-test.sh" ]; then
    "$HERE/test/run-logic-test.sh" > "$BD/logic-test.log" 2>&1 || { tail -30 "$BD/logic-test.log"; echo "FATAL: the host test failed"; exit 1; }
    tail -1 "$BD/logic-test.log"
else
    echo "(not in this copy)"
fi
python3 -I "$HERE/irq-audit.py" > "$BD/irq-audit.log" 2>&1 || { cat "$BD/irq-audit.log"; echo "FATAL: the interrupt-path audit failed"; exit 1; }
tail -1 "$BD/irq-audit.log"

echo "=== 1. cpuspeed_resident.pef ($VARIANT) ==="
cmake -S "$HERE" -B "$BD" -DCMAKE_TOOLCHAIN_FILE="$TC" "$CFLAGS_ARG" >/dev/null
if ! cmake --build "$BD" --target cpuspeed_pef > "$BD/pef-build.log" 2>&1; then
    command grep -E 'warning|error' "$BD/pef-build.log" || tail -20 "$BD/pef-build.log"
    echo "FATAL: the PowerPC build failed (all of it: $BD/pef-build.log)"; exit 1
fi
if command grep -E 'warning' "$BD/pef-build.log"; then echo "FATAL: the PowerPC build warned"; exit 1; fi
command grep -E 'patch-pef-main' "$BD/pef-build.log" || { echo "FATAL: main was not patched to DoDriverIO"; exit 1; }
[ -s "$BD/cpuspeed_resident.pef" ] || { echo "FATAL: cpuspeed_resident.pef not built"; exit 1; }
python3 -I "$EXPCHK" "$BD/cpuspeed_resident.pef"
ls -l "$BD/cpuspeed_resident.pef"

echo "=== 2. cpuspeed_init.flt (68K INIT) ==="
"$M68KGCC" -Wall -Wextra -Werror -Wno-multichar -O2 $DEF -I"$HERE" -Wl,--mac-flat "$HERE/cpuspeed_init.c" \
    -o "$BD/cpuspeed_init.flt"
ls -l "$BD/cpuspeed_init.flt"

echo "=== 3. cpuspeed_app.pef (the panel: a PowerPC application) ==="
if ! cmake --build "$BD" --target cpuspeed_app_pef > "$BD/app-build.log" 2>&1; then
    command grep -E 'warning|error' "$BD/app-build.log" || tail -20 "$BD/app-build.log"
    echo "FATAL: the panel's build failed (all of it: $BD/app-build.log)"; exit 1
fi
if command grep -E 'warning' "$BD/app-build.log"; then echo "FATAL: the panel's build warned"; exit 1; fi
[ -s "$BD/cpuspeed_app.pef" ] || { echo "FATAL: cpuspeed_app.pef not built"; exit 1; }
ls -l "$BD/cpuspeed_app.pef"
fi

echo "=== 4. Rez -> $NAME ==="
cp "$HERE/cpuspeed.r" "$BD/pack.r"
REZDEF=""; [ "$VARIANT" = qtest ] && REZDEF="-DCS_QTEST"      # Retro68's Rez: -D defines, -d is its debug log
( cd "$BD" && "$REZ" -I"$LIBRETRO_R" -I"$RINC" -I"$HERE" $REZDEF pack.r \
    -o "$NAME.bin" --cc "$NAME.dsk" --cc "$NAME" -t APPC -c AbCs --data cpuspeed_app.pef )
ls -l "$BD/$NAME.bin" "$BD/$NAME"
cmp -s "$BD/cpuspeed_app.pef" "$BD/$NAME" || { echo "FATAL: the data fork is not cpuspeed_app.pef"; exit 1; }

echo "=== 5. the custom icon ==="
mv "$BD/$NAME.bin" "$BD/$NAME.rez.bin"
python3 -I "$TOOLS/set-custom-icon.py" "$BD/$NAME.rez.bin" "$BD/$NAME.bin" --name "$NAME"
rm -f "$BD/$NAME.rez.bin"
FI="$(xattr -px com.apple.FinderInfo "$BD/$NAME" | tr -d ' \n')"
FI="$(python3 -I -c 'import sys; h=bytearray.fromhex(sys.argv[1]); h[8]|=0x04; print(h.hex())' "$FI")"
xattr -wx com.apple.FinderInfo "$FI" "$BD/$NAME"
python3 -I "$TOOLS/check-icon.py" "$BD/$NAME.bin" "$HERE/cpuspeed_icon.r"

echo "=== 6. the version: the number alone in Get Info, Extensions Manager and ASP (the rule of 2026-12-22) ==="
NUM="$(sed -n 's/^#define CS_VERSION *"\([^"]*\)".*/\1/p' "$HERE/cpuspeed_ver.h")"
[ -n "$NUM" ] || { echo "FATAL: no CS_VERSION in cpuspeed_ver.h"; exit 1; }
python3 -I "$TOOLS/check-vers.py" "$BD/$NAME.bin" "$NUM" || { echo "FATAL: the 'vers' is not $NUM alone"; exit 1; }
python3 -I "$TOOLS/check-desc.py" "$BD/$NAME.bin" || { echo "FATAL: no good description for Extensions Manager"; exit 1; }
if [ -n "$PACK" ]; then     # the code, read back out of the new file
    python3 -I "$TOOLS/bin-resource.py" "$BD/$NAME.bin" "INIT" 128 "$BD/.new.flt"
    python3 -I "$TOOLS/bin-resource.py" "$BD/$NAME.bin" "PPC " 128 "$BD/.new.pef"
    python3 -I "$TOOLS/bin-resource.py" "$BD/$NAME.bin" --data "$BD/.new.app"
    cmp "$BD/.given.flt" "$BD/.new.flt" && cmp "$BD/.given.pef" "$BD/.new.pef" && cmp "$BD/.given.app" "$BD/.new.app" || \
        { echo "FATAL: the code changed in packing"; exit 1; }
    rm -f "$BD/.given.flt" "$BD/.given.pef" "$BD/.given.app" "$BD/.new.flt" "$BD/.new.pef" "$BD/.new.app"
    echo "the code is the given file's, byte for byte"
fi
[ "$(xattr -p com.apple.FinderInfo "$BD/$NAME" 2>/dev/null | head -c 8)" = "APPCAbCs" ] || \
    { echo "FATAL: the fork-ful copy is not APPC/AbCs"; exit 1; }
[ $(( 0x$(xattr -px com.apple.FinderInfo "$BD/$NAME" | tr -d ' \n' | cut -c17-18) & 4 )) = 4 ] || \
    { echo "FATAL: the fork-ful copy lacks hasCustomIcon"; exit 1; }
echo "=== done: md5 .bin $(md5 -q "$BD/$NAME.bin"), driver pef $(md5 -q "$BD/cpuspeed_resident.pef"), panel pef $(md5 -q "$BD/cpuspeed_app.pef") ==="
