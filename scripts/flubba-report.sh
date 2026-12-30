#!/bin/sh
# The report-only FluBBa binary-oracle cross-check: run FluBBa's self-checking
# SMS VDP test in MAME's Mark III driver (sg1000m3, the only no-BIOS 315-5124
# machine) and in cogmaster, then compare the two settled result screens. The
# ROM's own header names the export region, so the core runs its export profile
# while the reference is the Japanese Mark III; the line says both.
#
# The ROM states no licence, so ASSET_POLICY section 3 keeps it in the build
# tree or a local copy only, fetched at an access date with a recorded digest
# and never committed. This script reads no source and keeps no byte.
#
# It prints exactly one report line to stdout and writes no report file of its
# own, so the caller is the only writer and the line cannot be duplicated. It
# always exits 0: a missing ROM, MAME, converter, runner or comparator, a MAME
# error, a refused core load and a wrong geometry are written soft lines.
#
#   scripts/flubba-report.sh MAME RUNNER ROM
#   scripts/flubba-report.sh --self-test
#
# Fault prevented: a binary oracle that disagrees with the core and nobody sees
# it, and a lane whose own tooling failure turns the nightly queue red.
#
# Frame 300 is five emulated seconds, where the ROM's result screen is settled:
# the core's screen digest is the same at frames 300 and 600 and blank at 60
# and 180. The comparison is of the result screen, not of a picture claim.
#
# Environment:
#   MAME_COMPARE         comparator binary (default build/mame_compare)
#   FLUBBA_REPORT_CONVERT ImageMagick convert (default convert)
#   FLUBBA_REPORT_TIMEOUT seconds one MAME run may take (default 45)
set -eu

# On macOS a MAME run with -video none still opens as an app and takes the focus.
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MAME_COMPARE=${MAME_COMPARE:-build/mame_compare}
CONVERT=${FLUBBA_REPORT_CONVERT:-convert}

PREFIX='lane=flubba fixture=flubba_vdptest machine=sms video=sms region=export tv=ntsc frame=300 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture'

have() { command -v "$1" >/dev/null 2>&1; }

abs_path() { case $1 in /*) printf '%s' "$1" ;; *) printf '%s/%s' "$(pwd)" "$1" ;; esac; }

clean() { tr '\n' ' ' | sed "s|$SCRATCH|.|g" | cut -c1-160; }

line() { printf '%s %s\n' "$PREFIX" "$*"; }

# Runs the cross-check and prints its one line. MAME is the driver invocation
# (a native binary or the pinned Wine wrapper), RUNNER is cogmaster-run and ROM
# is the fetched VDPTEST.sms.
run_one() {
    mame=$1 runner=$2 rom=$3
    if [ ! -f "$rom" ]; then
        line "result=soft reason=no-rom"
        return 0
    fi
    if [ ! -x "$mame" ]; then
        line "result=soft reason=no-mame"
        return 0
    fi
    if ! have "$CONVERT"; then
        line "result=soft reason=no-convert"
        return 0
    fi
    if [ ! -x "$runner" ]; then
        line "result=soft reason=no-runner"
        return 0
    fi
    if [ ! -x "$MAME_COMPARE" ]; then
        line "result=soft reason=no-comparator"
        return 0
    fi
    SCRATCH=$(mktemp -d) || { line "result=soft reason=no-scratch"; return 0; }
    trap 'rm -rf "$SCRATCH"' EXIT INT TERM HUP
    cp "$rom" "$SCRATCH/vdptest.bin"
    snapname=snap
    mkdir -p "$SCRATCH/$snapname"
    TO=
    if have timeout; then
        TO="timeout -k 5 ${FLUBBA_REPORT_TIMEOUT:-45}"
    fi
    # A raw cartridge is loaded under the extension MAME's slot accepts, from
    # the scratch directory, so a Unix absolute path never reaches Wine.
    # shellcheck disable=SC2086 # fixed option words
    (cd "$SCRATCH" && $TO "$mame" sg1000m3 -cart vdptest.bin -video none -sound none \
        -seconds_to_run 5 -snapsize 268x224 -snapshot_directory "$snapname") \
        >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
        line "result=soft reason=mame-error detail=$(clean <"$SCRATCH/mame.err")"
        return 0
    }
    shot=$(find "$SCRATCH/$snapname" -name final.png -type f 2>/dev/null | sed -n '1p')
    if [ -z "${shot:-}" ]; then
        shot=$(find "$SCRATCH/$snapname" -name '*.png' -type f 2>/dev/null | sed -n '1p')
    fi
    if [ -z "${shot:-}" ] || [ ! -s "$shot" ]; then
        line "result=soft reason=no-snapshot"
        return 0
    fi
    mame_raw=$SCRATCH/mame.rgb
    core_png=$SCRATCH/core.png
    core_raw=$SCRATCH/core.rgb
    # A 192-line display sits at visible row 16 of the Mark III's 268x224 screen.
    if ! "$CONVERT" "$shot" -crop 256x192+2+16 +repage -depth 8 "RGB:$mame_raw" \
        2>"$SCRATCH/convert.err"; then
        line "result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
        return 0
    fi
    if ! "$runner" "$rom" --machine sms --region ntsc-u --video-mode sms --frames 300 \
        --png "300:$core_png" >/dev/null 2>"$SCRATCH/core.err"; then
        line "result=soft reason=core-refused detail=$(clean <"$SCRATCH/core.err")"
        return 0
    fi
    if ! "$CONVERT" "$core_png" -depth 8 "RGB:$core_raw" 2>"$SCRATCH/convert.err"; then
        line "result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
        return 0
    fi
    want=$((256 * 192 * 3))
    got_mame=$(wc -c <"$mame_raw" | tr -d ' ')
    got_core=$(wc -c <"$core_raw" | tr -d ' ')
    if [ "$got_mame" -ne "$want" ] || [ "$got_core" -ne "$want" ]; then
        line "result=soft reason=geometry detail=mame=$got_mame core=$got_core want=$want"
        return 0
    fi
    out=$("$MAME_COMPARE" --palette sms --width 256 "$mame_raw" "$core_raw" 2>&1) && {
        line "result=match"
        return 0
    }
    rc=$?
    if [ "$rc" -eq 1 ]; then
        dot=$(printf '%s\n' "$out" | sed -n 's/^first difference at \([0-9]*,[0-9]*\).*/\1/p' | head -n 1)
        if [ -n "$dot" ]; then
            line "result=diff first=$dot detail=$(printf '%s\n' "$out" | clean)"
        else
            line "result=diff detail=$(printf '%s\n' "$out" | clean)"
        fi
    else
        line "result=error reason=comparator detail=$(printf '%s\n' "$out" | clean)"
    fi
    return 0
}

# Proves the one-line grammar, the sms palette wiring, the missing-input soft
# lines and the geometry guard without a real emulator.
self_test() {
    SCRATCH=$(mktemp -d) || return 1
    trap 'rm -rf "$SCRATCH"' EXIT
    ROM=$SCRATCH/VDPTEST.sms
    dd if=/dev/zero of="$ROM" bs=32768 count=1 2>/dev/null || return 1

    mame_stub=$SCRATCH/mame-stub
    printf '#!/bin/sh\ndir=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  -snapshot_directory) dir=$2; shift 2 ;;\n  *) shift ;;\n  esac\ndone\n[ -n "$dir" ] && [ "$SDL_VIDEODRIVER$SDL_AUDIODRIVER" = dummydummy ] || exit 1\nmkdir -p "$dir" && printf x > "$dir/final.png"\n' >"$mame_stub"
    convert_stub=$SCRATCH/convert-stub
    printf '#!/bin/sh\nout= crop=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  -crop) crop=$2; shift 2 ;;\n  RGB:*) out=${1#RGB:}; shift ;;\n  *) shift ;;\n  esac\ndone\nif [ -n "$crop" ] && [ "$crop" != 256x192+2+16 ]; then\n  echo "wrong crop $crop" >&2; exit 1\nfi\ndd if=/dev/zero of="$out" bs=${FLUBBA_BYTES:-147456} count=1 2>/dev/null\n' >"$convert_stub"
    runner_stub=$SCRATCH/runner-stub
    printf '#!/bin/sh\nfor a in "$@"; do\n  case $a in\n  300:*) printf x > "${a#300:}" ;;\n  esac\ndone\nexit 0\n' >"$runner_stub"
    compare_stub=$SCRATCH/compare-stub
    printf '#!/bin/sh\np= w= prev=\nfor a in "$@"; do\n  case $a in\n  sms) [ "$prev" = --palette ] && p=$a ;;\n  256) [ "$prev" = --width ] && w=$a ;;\n  esac\n  prev=$a\ndone\n[ "$p" = sms ] && [ "$w" = 256 ] || exit 3\nif [ "${COMPARE_RC:-0}" -eq 1 ]; then\n  echo "first difference at 1,2: SMS index 3, expected 4"\nfi\nexit "${COMPARE_RC:-0}"\n' >"$compare_stub"
    chmod +x "$mame_stub" "$convert_stub" "$runner_stub" "$compare_stub"

    MAME_COMPARE=$compare_stub CONVERT=$convert_stub
    export MAME_COMPARE CONVERT FLUBBA_BYTES

    # A match is exactly one line carrying every field, and the comparator
    # receiving --palette sms --width 256 proves the wiring.
    FLUBBA_BYTES=147456
    export FLUBBA_BYTES
    out=$(run_one "$mame_stub" "$runner_stub" "$ROM")
    [ "$(printf '%s\n' "$out" | grep -c .)" -eq 1 ] || {
        echo "flubba-report self-test: the run did not print exactly one line" >&2
        printf '%s\n' "$out" >&2
        return 1
    }
    [ "$out" = "$PREFIX result=match" ] || {
        echo "flubba-report self-test: the match line is incomplete or the palette and width wiring is wrong" >&2
        printf '%s\n' "$out" >&2
        return 1
    }

    # A missing ROM and a missing MAME are each one soft line.
    out=$(run_one "$mame_stub" "$runner_stub" "$SCRATCH/absent.sms")
    [ "$out" = "$PREFIX result=soft reason=no-rom" ] || {
        echo "flubba-report self-test: a missing ROM was not a soft line" >&2
        printf '%s\n' "$out" >&2
        return 1
    }
    out=$(run_one "$SCRATCH/absent-mame" "$runner_stub" "$ROM")
    [ "$out" = "$PREFIX result=soft reason=no-mame" ] || {
        echo "flubba-report self-test: a missing MAME was not a soft line" >&2
        printf '%s\n' "$out" >&2
        return 1
    }

    # A wrong raw size is a written geometry soft line.
    FLUBBA_BYTES=10
    export FLUBBA_BYTES
    out=$(run_one "$mame_stub" "$runner_stub" "$ROM")
    printf '%s\n' "$out" | grep -q 'result=soft reason=geometry' || {
        echo "flubba-report self-test: a geometry mismatch was not a soft line" >&2
        printf '%s\n' "$out" >&2
        return 1
    }

    # A difference names the first differing dot.
    FLUBBA_BYTES=147456 COMPARE_RC=1
    export FLUBBA_BYTES COMPARE_RC
    out=$(run_one "$mame_stub" "$runner_stub" "$ROM")
    printf '%s\n' "$out" | grep -q 'result=diff first=1,2' || {
        echo "flubba-report self-test: a difference did not name its first dot" >&2
        printf '%s\n' "$out" >&2
        return 1
    }

    echo "flubba-report self-test: the one-line grammar, the sms palette and width wiring, the missing-input soft lines and the geometry guard pass"
    return 0
}

if [ "$#" -eq 1 ] && [ "$1" = --self-test ]; then
    self_test
    exit $?
fi
if [ "$#" -ne 3 ]; then
    echo "usage: flubba-report.sh MAME RUNNER ROM" >&2
    echo "       flubba-report.sh --self-test" >&2
    exit 2
fi
MAME=$(abs_path "$1") RUNNER=$(abs_path "$2") ROM=$(abs_path "$3")
MAME_COMPARE=$(abs_path "$MAME_COMPARE")
run_one "$MAME" "$RUNNER" "$ROM"
exit 0
