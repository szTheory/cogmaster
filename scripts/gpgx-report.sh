#!/bin/sh
# The report-only Genesis Plus GX comparison lane: run the released libretro
# core through the in-process host's oracle mode over every image the MAME lane
# enumerates, run the same image through cogmaster-run, and compare the two
# pictures dot by dot. Both lanes read the one fixture matrix through
# scripts/mame-report.sh --list, so a fixture added there is never missed here.
#
# GPGX is corroboration, not a referee. It renders every non-blank picture in
# the left half only, while MAME agrees with the core on the same fixtures, so a
# GPGX-only difference is an oracle limitation. This lane still writes the same
# result vocabulary, and the classifier puts a GPGX-only difference in the
# corroboration section of the issue, never in the divergence list.
#
# It writes one line per image to REPORT_DIR/report.txt and always exits 0.
#
#   scripts/gpgx-report.sh GPGX_CORE FIXTURES RUNNER HOST REPORT_DIR
#   scripts/gpgx-report.sh --self-test
#
# Fault prevented: a second emulator's picture drifting from the core's unseen,
# and a lane whose own tooling failure turns the nightly queue red. A missing
# core, host, runner, converter or comparator, a host failure, a refused core
# load and a jammed run each become a written report line; no comparison result
# is an exit status.
#
# Environment:
#   MAME_COMPARE        comparator binary (default build/mame_compare)
#   GPGX_REPORT_CONVERT ImageMagick convert (default convert)
#   GPGX_REPORT_LIST    the listing script (default this directory's mame-report.sh)
#   GPGX_REPORT_TIMEOUT seconds one oracle run may take (default 60)
#   MATRIX              fixture matrix (default tests/oracle/fixtures.txt)
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MAME_COMPARE=${MAME_COMPARE:-build/mame_compare}
CONVERT=${GPGX_REPORT_CONVERT:-convert}
LIST=${GPGX_REPORT_LIST:-$SCRIPT_DIR/mame-report.sh}

have() { command -v "$1" >/dev/null 2>&1; }

abs_path() { case $1 in /*) printf '%s' "$1" ;; *) printf '%s/%s' "$(pwd)" "$1" ;; esac; }

# Sanitise a tool message so the report never names a build or scratch path.
clean() { tr '\n' ' ' | sed "s|$SCRATCH|.|g; s|$FIXTURES|fixtures|g" | cut -c1-160; }

emit() { printf '%s\n' "$*" >>"$REPORT/report.txt"; }

# The core's region option for a matrix region token.
core_region() {
    case $1 in
    japan) printf ntsc-j ;;
    pal) printf pal ;;
    *) printf ntsc-u ;;
    esac
}

# The runner's machine option for a matrix machine token.
runner_machine() {
    case $1 in
    sg) printf sg1000 ;;
    *) printf '%s' "$1" ;;
    esac
}

# The report-line prefix every result shares. reference_region is the row's own
# region because the oracle is set to the same region as the core; detail= is
# last on every line that has one, so an external message cannot forge a token.
line_prefix() {
    _file=$1 _video=$2 _machine=$3 _region=$4 _tv=$5 _slot=$6 _class=$7
    _stem=${_file%.*}
    if [ "$_class" = refused ]; then
        _dev=refused
    elif [ "$_slot" != none ]; then
        _dev="slot-$_slot"
    else
        _dev=cart
    fi
    printf 'lane=gpgx fixture=%s machine=%s video=%s region=%s tv=%s frame=60 reference=gpgx reference_region=%s device=%s class=%s' \
        "$_stem" "$_machine" "$_video" "$_region" "$_tv" "$_region" "$_dev" "$_class"
}

# Compare one image. FILE is the fixture filename, MACHINE the ledger token,
# VIDEO sms or gg, REGION export or japan, TV ntsc or pal, LINES the visible
# height, SLOT the matrix slot column and CLASS the matrix class. The oracle
# delivers its own geometry; the expected size is the row's own, so a 224- or
# 240-line row is a written soft line unless GPGX renders that height.
run_one() {
    file=$1 machine=$2 video=$3 region=$4 tv=$5 lines=$6 slot=$7 class=$8
    stem=${file%.*}
    prefix=$(line_prefix "$file" "$video" "$machine" "$region" "$tv" "$slot" "$class")
    case $machine in
    gg) want_w=160 want_h=144 ;;
    *) want_w=256 want_h=$lines ;;
    esac
    # A missing input is a report line, not an abort under set -e, so the rows
    # after it still appear and the report never ends mid-lane.
    if [ ! -f "$FIXTURES/$file" ]; then
        emit "$prefix result=soft reason=no-fixture"
        return 0
    fi
    if [ ! -f "$GPGX_CORE" ]; then
        emit "$prefix result=soft reason=no-core"
        return 0
    fi
    if [ ! -x "$HOST" ]; then
        emit "$prefix result=soft reason=no-host"
        return 0
    fi
    if [ ! -x "$RUNNER" ]; then
        emit "$prefix result=soft reason=no-runner"
        return 0
    fi
    if ! have "$CONVERT"; then
        emit "$prefix result=soft reason=no-convert"
        return 0
    fi
    if [ ! -x "$MAME_COMPARE" ]; then
        emit "$prefix result=soft reason=no-comparator"
        return 0
    fi
    gpgx_raw=$SCRATCH/gpgx-$stem.rgb
    core_png=$SCRATCH/core-$stem.png
    core_raw=$SCRATCH/core-$stem.rgb
    TO=
    if have timeout; then
        TO="timeout -k 5 ${GPGX_REPORT_TIMEOUT:-60}"
    fi
    # The oracle is set to the row's own region, so the two pictures are the
    # same profile and a difference is a picture difference, not a region one.
    # shellcheck disable=SC2086 # fixed option words
    rc=0
    $TO "$HOST" "$GPGX_CORE" oracle "$FIXTURES/$file" 60 "$gpgx_raw" "$machine" "$region" \
        >"$SCRATCH/host.out" 2>"$SCRATCH/host.err" || rc=$?
    if [ "$rc" -ne 0 ]; then
        if [ "$rc" -eq 124 ]; then
            emit "$prefix result=soft reason=host-timeout detail=$(clean <"$SCRATCH/host.err")"
        else
            emit "$prefix result=soft reason=core-refused detail=$(clean <"$SCRATCH/host.err")"
        fi
        return 0
    fi
    rmachine=$(runner_machine "$machine")
    cregion=$(core_region "$region")
    if ! "$RUNNER" "$FIXTURES/$file" --machine "$rmachine" --region "$cregion" --video-mode "$video" \
        --frames 60 --png "60:$core_png" >/dev/null 2>"$SCRATCH/core.err"; then
        emit "$prefix result=soft reason=core-refused detail=$(clean <"$SCRATCH/core.err")"
        return 0
    fi
    # A Game Gear machine in SMS video mode draws 256x192 in the core; its own
    # Game Gear crop is 160x144 at 48,24, which is the picture to compare.
    if [ "$machine" = gg ] && [ "$video" = sms ]; then
        if ! "$CONVERT" "$core_png" -crop 160x144+48+24 +repage -depth 8 "RGB:$core_raw" \
            2>"$SCRATCH/convert.err"; then
            emit "$prefix result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
            return 0
        fi
    elif ! "$CONVERT" "$core_png" -depth 8 "RGB:$core_raw" 2>"$SCRATCH/convert.err"; then
        emit "$prefix result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
        return 0
    fi
    # Before comparing, check each raw file is exactly the expected byte count;
    # a mismatch is a written soft line, never a false divergence.
    want=$((want_w * want_h * 3))
    got_gpgx=$(wc -c <"$gpgx_raw" | tr -d ' ')
    got_core=$(wc -c <"$core_raw" | tr -d ' ')
    if [ "$got_gpgx" -ne "$want" ] || [ "$got_core" -ne "$want" ]; then
        emit "$prefix result=soft reason=gpgx-geometry detail=gpgx=$got_gpgx core=$got_core want=$want"
        return 0
    fi
    out=$("$MAME_COMPARE" --palette rgb444 --width "$want_w" "$gpgx_raw" "$core_raw" 2>&1) && {
        emit "$prefix result=match"
        return 0
    }
    rc=$?
    if [ "$rc" -eq 1 ]; then
        dot=$(printf '%s\n' "$out" | sed -n 's/^first difference at \([0-9]*,[0-9]*\).*/\1/p' | head -n 1)
        if [ -n "$dot" ]; then
            emit "$prefix result=diff first=$dot detail=$(printf '%s\n' "$out" | clean)"
        else
            emit "$prefix result=diff detail=$(printf '%s\n' "$out" | clean)"
        fi
    else
        emit "$prefix result=error reason=comparator detail=$(printf '%s\n' "$out" | clean)"
    fi
    return 0
}

run_lane() {
    : >"$REPORT/report.txt"
    rows=
    if ! rows=$("$LIST" --list "$FIXTURES" 2>/dev/null) || [ -z "$rows" ]; then
        emit "lane=gpgx fixture=all machine=all video=all region=all tv=all frame=60 reference=gpgx reference_region=all device=none class=matrix result=soft reason=no-matrix"
        cat "$REPORT/report.txt"
        return 0
    fi
    printf '%s\n' "$rows" >"$SCRATCH/rows.txt"
    while IFS= read -r row; do
        [ -n "$row" ] || continue
        # shellcheck disable=SC2046 # the listing prints space-free fields
        set -- $row
        run_one "$1" "$2" "$3" "$4" "$5" "$6" "$7" "$8"
    done <"$SCRATCH/rows.txt"
    cat "$REPORT/report.txt"
}

# Proves the shared listing, the report grammar, the comparator wiring, the
# missing-input soft lines and the geometry guard without a real emulator.
self_test() {
    SCRATCH=$(mktemp -d) || return 1
    trap 'rm -rf "$SCRATCH"' EXIT
    REPORT=$SCRATCH/report FIXTURES=$SCRATCH/fixtures
    mkdir -p "$REPORT" "$FIXTURES" || return 1
    for name in plain.sms probe.sms ports.sms boot.gg; do
        dd if=/dev/zero of="$FIXTURES/$name" bs=32768 count=1 2>/dev/null || return 1
    done
    GPGX_CORE=$SCRATCH/core.so
    : >"$GPGX_CORE"

    host_stub=$SCRATCH/host-stub
    printf '#!/bin/sh\nraw=$5 machine=$6 region=$7\nprintf "%%s %%s\\n" "$machine" "$region" > "$HOST_ARGS"\ncase $machine in\ngg) n=69120 ;;\n*) n=147456 ;;\nesac\ndd if=/dev/zero of="$raw" bs=$n count=1 2>/dev/null\n' >"$host_stub"
    convert_stub=$SCRATCH/convert-stub
    printf '#!/bin/sh\nout= crop=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  -crop) crop=$2; shift 2 ;;\n  RGB:*) out=${1#RGB:}; shift ;;\n  *) shift ;;\n  esac\ndone\nif [ -n "${EXPECT_CROP:-}" ] && [ "$crop" != "$EXPECT_CROP" ]; then\n  echo "wrong crop $crop" >&2; exit 1\nfi\nif [ -z "${EXPECT_CROP:-}" ] && [ -n "$crop" ]; then\n  echo "unexpected crop $crop" >&2; exit 1\nfi\ndd if=/dev/zero of="$out" bs=${CONVERT_BYTES:-147456} count=1 2>/dev/null\n' >"$convert_stub"
    runner_stub=$SCRATCH/runner-stub
    printf '#!/bin/sh\nfor a in "$@"; do\n  case $a in\n  60:*) printf x > "${a#60:}" ;;\n  esac\ndone\nexit 0\n' >"$runner_stub"
    compare_stub=$SCRATCH/compare-stub
    printf '#!/bin/sh\np= w= prev=\nfor a in "$@"; do\n  case $a in\n  rgb444) [ "$prev" = --palette ] && p=$a ;;\n  160|256) [ "$prev" = --width ] && w=$a ;;\n  esac\n  prev=$a\ndone\n[ "$p" = rgb444 ] || exit 3\n[ "$w" = "${EXPECT_WIDTH:-256}" ] || exit 3\nif [ "${COMPARE_RC:-0}" -eq 1 ]; then\n  echo "first difference at 3,4: palette entry 1, expected 2"\nfi\nexit "${COMPARE_RC:-0}"\n' >"$compare_stub"
    list_stub=$SCRATCH/list-stub
    printf '#!/bin/sh\nexit 1\n' >"$list_stub"
    chmod +x "$host_stub" "$convert_stub" "$runner_stub" "$compare_stub" "$list_stub"

    HOST=$host_stub RUNNER=$runner_stub CONVERT=$convert_stub MAME_COMPARE=$compare_stub
    export HOST_ARGS=$SCRATCH/host.args

    # An SMS match names every field, hands the oracle the row's machine and
    # region, and hands the comparator rgb444 at the 256-dot width.
    : >"$REPORT/report.txt"
    run_one plain.sms sms sms export ntsc 192 none picture
    grep -qxF 'lane=gpgx fixture=plain machine=sms video=sms region=export tv=ntsc frame=60 reference=gpgx reference_region=export device=cart class=picture result=match' "$REPORT/report.txt" || {
        echo "gpgx-report self-test: the SMS grammar line is incomplete" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }
    grep -qxF 'sms export' "$HOST_ARGS" || {
        echo "gpgx-report self-test: the oracle did not receive the row's machine and region" >&2
        return 1
    }

    # A Game Gear picture is 160 dots wide and needs no crop.
    EXPECT_WIDTH=160 CONVERT_BYTES=69120
    export EXPECT_WIDTH CONVERT_BYTES
    : >"$REPORT/report.txt"
    run_one boot.gg gg gg export ntsc 192 none picture
    grep -qxF 'lane=gpgx fixture=boot machine=gg video=gg region=export tv=ntsc frame=60 reference=gpgx reference_region=export device=cart class=picture result=match' "$REPORT/report.txt" || {
        echo "gpgx-report self-test: the Game Gear row did not pass --palette rgb444 --width 160" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # A Game Gear machine in SMS video mode crops the core's 256x192 picture to
    # its own 160x144 window at 48,24.
    EXPECT_CROP=160x144+48+24
    export EXPECT_CROP
    : >"$REPORT/report.txt"
    run_one ports.sms gg sms export ntsc 192 none picture
    grep -qxF 'lane=gpgx fixture=ports machine=gg video=sms region=export tv=ntsc frame=60 reference=gpgx reference_region=export device=cart class=picture result=match' "$REPORT/report.txt" || {
        echo "gpgx-report self-test: the Game Gear SMS-video row did not crop at 160x144+48+24" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }
    unset EXPECT_CROP
    EXPECT_WIDTH=256 CONVERT_BYTES=147456
    export EXPECT_WIDTH CONVERT_BYTES

    # A missing core is a written soft line, not an abort.
    : >"$REPORT/report.txt"
    GPGX_CORE=/nonexistent/core.so
    run_one plain.sms sms sms export ntsc 192 none picture
    grep -qxF 'lane=gpgx fixture=plain machine=sms video=sms region=export tv=ntsc frame=60 reference=gpgx reference_region=export device=cart class=picture result=soft reason=no-core' "$REPORT/report.txt" || {
        echo "gpgx-report self-test: a missing core did not become a soft line" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }
    GPGX_CORE=$SCRATCH/core.so

    # A 224-line row whose oracle frame is 192 lines is a written geometry soft
    # line, never a divergence: only the 192-line geometry is measured.
    : >"$REPORT/report.txt"
    run_one probe.sms sms sms export ntsc 224 none picture
    grep -q 'result=soft reason=gpgx-geometry' "$REPORT/report.txt" || {
        echo "gpgx-report self-test: a 224-line row with a 192-line frame was not a geometry soft line" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # A difference names the first differing dot.
    COMPARE_RC=1
    export COMPARE_RC
    : >"$REPORT/report.txt"
    run_one plain.sms sms sms export ntsc 192 none picture
    grep -q 'result=diff first=3,4' "$REPORT/report.txt" || {
        echo "gpgx-report self-test: a difference did not name its first dot" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }
    unset COMPARE_RC

    # A listing that fails or prints nothing is one soft line and exit 0.
    LIST=$list_stub
    : >"$REPORT/report.txt"
    run_lane
    grep -qxF 'lane=gpgx fixture=all machine=all video=all region=all tv=all frame=60 reference=gpgx reference_region=all device=none class=matrix result=soft reason=no-matrix' "$REPORT/report.txt" || {
        echo "gpgx-report self-test: a missing matrix was not a no-matrix soft line" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    echo "gpgx-report self-test: the shared listing and grammar, the rgb444 palette and width wiring, the Game Gear crop, the missing-core soft line and the geometry guard pass"
    return 0
}

if [ "$#" -eq 1 ] && [ "$1" = --self-test ]; then
    self_test
    exit $?
fi
if [ "$#" -ne 5 ]; then
    echo "usage: gpgx-report.sh GPGX_CORE FIXTURES RUNNER HOST REPORT_DIR" >&2
    echo "       gpgx-report.sh --self-test" >&2
    exit 2
fi
GPGX_CORE=$(abs_path "$1") FIXTURES=$(abs_path "$2") RUNNER=$(abs_path "$3") HOST=$(abs_path "$4")
MAME_COMPARE=$(abs_path "$MAME_COMPARE")
REPORT=$5
mkdir -p "$REPORT"
SCRATCH=$(mktemp -d) || exit 1
trap 'rm -rf "$SCRATCH"' EXIT INT TERM HUP
run_lane
exit 0
