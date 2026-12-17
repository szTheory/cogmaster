#!/bin/sh
# The report-only MAME comparison lane: run the released MAME binary over every
# owned SG-1000 fixture and the owned Game Gear fixture, run the same image
# through cogmaster-run, and compare every dot. The SG-1000 rows map both
# pictures to the TMS9918A palette; the Game Gear row uses MAME's gamegear
# driver at 160x144 and gives the comparator that width and the rgb444 palette
# mode, because the Game Gear's own palette is not the TMS9918A's. It writes one
# line per fixture to REPORT_DIR/report.txt and always exits 0.
#
#   scripts/mame-report.sh MAME FIXTURES RUNNER REPORT_DIR
#   scripts/mame-report.sh --self-test
#
# Fault prevented: an external emulator's picture drifting from the core's
# unseen, and a lane whose own tooling failure turns the nightly queue red. A
# missing binary or converter, a MAME usage error and a comparator read or size
# error each become a written report line; no comparison result is an exit
# status.
#
# Board fixtures mount the real board slot device, mirrored from the pinned
# hash/sg1000.xml (slot feature: castle, othello, dahjee_typea, dahjee_typeb)
# through a generated local software list installed as hash/sg1000.xml. This
# script reads no emulator source.
#
# Environment:
#   MAME_COMPARE          comparator binary (default build/mame_compare)
#   MAME_REPORT_CONVERT   ImageMagick convert (default convert)
#   MAME_REPORT_ZIP       zip (default zip)
#   MAME_REPORT_TIMEOUT   seconds one MAME run may take (default 45)
set -eu

MAME_COMPARE=${MAME_COMPARE:-build/mame_compare}
CONVERT=${MAME_REPORT_CONVERT:-convert}
ZIP=${MAME_REPORT_ZIP:-zip}

have() { command -v "$1" >/dev/null 2>&1; }

# A program named relative to the caller is made absolute once, because MAME
# runs from a scratch directory.
abs_path() { case $1 in /*) printf '%s' "$1" ;; *) printf '%s/%s' "$(pwd)" "$1" ;; esac; }

# Sanitise a tool message so the report never names a build or scratch path.
clean() { tr '\n' ' ' | sed "s|$SCRATCH|.|g; s|$FIXTURES|fixtures|g" | cut -c1-160; }

emit() { printf '%s\n' "$*" >>"$REPORT/report.txt"; }

# One SHA-1, from whichever digest tool the host provides.
sha1_of() {
    if have sha1sum; then
        sha1sum "$1" | cut -d' ' -f1
    elif have shasum; then
        shasum -a 1 "$1" | cut -d' ' -f1
    else
        return 1
    fi
}

# One IEEE CRC-32 through the host's Python, the only tool on both the Linux
# runner and a Mac. A missing interpreter is a soft report line, not a failure.
crc32_of() {
    have python3 || return 1
    python3 -I -c 'import sys, zlib; print("%08x" % (zlib.crc32(open(sys.argv[1], "rb").read()) & 0xffffffff))' "$1"
}

# The five compared board fixtures, with the slot device the pinned softlist
# names and the RAM dataarea size it declares. The tie image is not here: the
# core refuses it, so there is no core frame to compare.
write_softlist() {
    hashdir=$SCRATCH/hash
    romdir=$SCRATCH/roms
    mkdir -p "$hashdir" "$romdir" || return 1
    # shellcheck disable=SC2086 # the five owned board images, fixed names
    (cd "$FIXTURES" && "$ZIP" -q -X -j "$romdir/sg1000.zip" \
        sg_board_castle.sg sg_board_othello.sg sg_board_dahjee_a.sg \
        sg_board_dahjee_b.sg sg_board_scan.sg) || return 1
    {
        echo '<?xml version="1.0" encoding="UTF-8"?>'
        echo '<!DOCTYPE softwarelist SYSTEM "softwarelist.dtd">'
        echo '<softwarelist name="sg1000" description="cogmaster owned SG-1000 board fixtures">'
        for spec in \
            'sg_board_castle castle 8192' \
            'sg_board_othello othello 2048' \
            'sg_board_dahjee_a dahjee_typea 9216' \
            'sg_board_dahjee_b dahjee_typeb 8192' \
            'sg_board_scan castle 8192'; do
            set -- $spec
            name=$1 slot=$2 ram=$3
            crc=$(crc32_of "$FIXTURES/$name.sg") || return 1
            sha1=$(sha1_of "$FIXTURES/$name.sg") || return 1
            echo "  <software name=\"$name\">"
            echo "    <description>$name</description>"
            echo '    <year>1986</year>'
            echo '    <publisher>cogmaster fixture</publisher>'
            echo '    <part name="cart" interface="sg1000_cart">'
            echo "      <feature name=\"slot\" value=\"$slot\"/>"
            echo '      <dataarea name="rom" size="32768">'
            echo "        <rom name=\"$name.sg\" size=\"32768\" crc=\"$crc\" sha1=\"$sha1\" offset=\"0\"/>"
            echo '      </dataarea>'
            echo "      <dataarea name=\"ram\" size=\"$ram\">"
            echo '      </dataarea>'
            echo '    </part>'
            echo '  </software>'
        done
        echo '</softwarelist>'
    } >"$hashdir/sg1000.xml"
}

# MAME 0.289 takes no -snapshot option, but the released man page says that
# -seconds_to_run writes a screenshot called final.png to the game's snapshot
# directory on exit. That is the picture to compare: a static fixture's final
# frame is the frame the runner's --png 60 writes.
mame_detail() { tr -d '\r' | grep -viE 'ALSA lib|winediag|err:module' | clean; }

# The compared fixtures: filename, kind, slot device and machine. The tie image
# is not here: the core refuses it, so there is no core frame to compare.
fixture_list() {
    cat <<'FIXTURES'
sg_modes_g1.sg plain - sg1000
sg_modes_g2.sg plain - sg1000
sg_modes_text.sg plain - sg1000
sg_modes_multi.sg plain - sg1000
sg_board_castle.sg board castle sg1000
sg_board_othello.sg board othello sg1000
sg_board_dahjee_a.sg board dahjee_typea sg1000
sg_board_dahjee_b.sg board dahjee_typeb sg1000
sg_board_scan.sg board castle sg1000
boot_to_play.gg gg - gg
FIXTURES
}

# Compare one fixture. FILE is the fixture filename, KIND is plain (raw -cart
# path), board (a slot device named by SLOT) or gg (the Game Gear cart), and
# MACHINE is sg1000 or gg.
run_one() {
    file=$1 kind=$2 slot=$3 machine=$4
    name=${file%.*}
    device=cart
    [ "$kind" = board ] && device="slot-$slot"
    # A missing fixture is a report line, not an abort under set -e, so the rows
    # after it still appear and the report never ends mid-lane.
    if [ ! -f "$FIXTURES/$file" ]; then
        emit "fixture=$name device=$device frame=60 result=soft reason=no-fixture"
        return 0
    fi
    if [ ! -x "$MAME" ]; then
        emit "fixture=$name device=$device frame=60 result=soft reason=no-mame"
        return 0
    fi
    if ! have "$CONVERT"; then
        emit "fixture=$name device=$device frame=60 result=soft reason=no-convert"
        return 0
    fi
    snapname=snap-$name
    snap=$SCRATCH/$snapname
    mkdir -p "$snap"
    cp "$FIXTURES/$file" "$SCRATCH/$file"
    # A raw cartridge is loaded under the extension MAME's slot accepts.
    cp "$FIXTURES/$file" "$SCRATCH/$name.bin"
    # Each MAME run is bounded, so one jammed run cannot hold the lane open.
    TO=
    if have timeout; then
        TO="timeout -k 5 ${MAME_REPORT_TIMEOUT:-45}"
    fi
    # The released binary is a Windows program: a Unix absolute path reaches it
    # as a drive-relative one, so run from the scratch directory and name every
    # output relatively.
    if [ "$machine" = gg ]; then
        # shellcheck disable=SC2086 # fixed option words
        (cd "$SCRATCH" && $TO "$MAME" gamegear -cart "$name.bin" -video none -sound none \
            -seconds_to_run 1 -snapsize 160x144 -snapshot_directory "$snapname") \
            >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
            emit "fixture=$name device=$device frame=60 result=soft reason=mame-error detail=$(mame_detail <"$SCRATCH/mame.err")"
            return 0
        }
    elif [ "$kind" = board ]; then
        # shellcheck disable=SC2086 # fixed option words
        (cd "$SCRATCH" && $TO "$MAME" sg1000 -cart "sg1000:$name" -hashpath hash \
            -rompath roms -video none -sound none -seconds_to_run 1 \
            -snapsize 256x192 -snapshot_directory "$snapname") >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
            emit "fixture=$name device=$device frame=60 result=soft reason=mame-error detail=$(mame_detail <"$SCRATCH/mame.err")"
            return 0
        }
    else
        # shellcheck disable=SC2086 # fixed option words
        (cd "$SCRATCH" && $TO "$MAME" sg1000 -cart "$name.bin" -video none -sound none \
            -seconds_to_run 1 -snapsize 256x192 -snapshot_directory "$snapname") \
            >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
            emit "fixture=$name device=$device frame=60 result=soft reason=mame-error detail=$(mame_detail <"$SCRATCH/mame.err")"
            return 0
        }
    fi
    # MAME names the automatic screenshot final.png; its directory may be the
    # snapshot directory or a per-game folder under it. Any PNG is a usable
    # fallback for a build that names its snapshot another way.
    shot=$(find "$snap" -name final.png -type f 2>/dev/null | sed -n '1p')
    if [ -z "${shot:-}" ]; then
        shot=$(find "$snap" -name '*.png' -type f 2>/dev/null | sed -n '1p')
    fi
    if [ ! -s "$shot" ]; then
        emit "fixture=$name device=$device frame=60 result=soft reason=no-snapshot detail=$(cat "$SCRATCH/mame.out" "$SCRATCH/mame.err" 2>/dev/null | mame_detail)"
        return 0
    fi
    core_png=$SCRATCH/core-$name.png
    if [ "$machine" = gg ]; then
        if ! "$RUNNER" "$FIXTURES/$file" --machine gg --region ntsc-u --video-mode gg \
            --frames 60 --png "60:$core_png" >/dev/null 2>"$SCRATCH/core.err"; then
            emit "fixture=$name device=$device frame=60 result=soft reason=core-refused detail=$(clean <"$SCRATCH/core.err")"
            return 0
        fi
    elif ! "$RUNNER" "$FIXTURES/$file" --machine sg1000 --region ntsc-u --video-mode sms \
        --frames 60 --png "60:$core_png" >/dev/null 2>"$SCRATCH/core.err"; then
        emit "fixture=$name device=$device frame=60 result=soft reason=core-refused detail=$(clean <"$SCRATCH/core.err")"
        return 0
    fi
    if ! "$CONVERT" "$shot" -depth 8 "RGB:$SCRATCH/mame-$name.rgb" 2>"$SCRATCH/convert.err" ||
        ! "$CONVERT" "$core_png" -depth 8 "RGB:$SCRATCH/core-$name.rgb" 2>>"$SCRATCH/convert.err"; then
        emit "fixture=$name device=$device frame=60 result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
        return 0
    fi
    # The Game Gear row compares 12-bit RGB444 values directly: its palette is
    # not the TMS9918A's sixteen, and both writers expand each nibble by 0x11.
    width_arg=
    [ "$machine" = gg ] && width_arg="--palette rgb444 --width 160"
    # shellcheck disable=SC2086 # fixed option words, or nothing
    out=$("$MAME_COMPARE" $width_arg "$SCRATCH/mame-$name.rgb" "$SCRATCH/core-$name.rgb" 2>&1) && {
        emit "fixture=$name device=$device frame=60 result=match"
        return 0
    }
    rc=$?
    if [ "$rc" -eq 1 ]; then
        dot=$(printf '%s\n' "$out" | sed -n 's/^first difference at \([0-9]*,[0-9]*\).*/\1/p' | head -n 1)
        if [ -n "$dot" ]; then
            emit "fixture=$name device=$device frame=60 result=diff first=$dot detail=$(printf '%s\n' "$out" | clean)"
        else
            emit "fixture=$name device=$device frame=60 result=diff detail=$(printf '%s\n' "$out" | clean)"
        fi
    else
        emit "fixture=$name device=$device frame=60 result=error reason=comparator detail=$(printf '%s\n' "$out" | clean)"
    fi
    return 0
}

# The tie image is expected to be refused by the core, so MAME is never run for it:
# the reported result follows the runner's actual exit status, so a regression that
# loads the tie (exit 0) or fails another way is not written down as a refusal.
run_tie() {
    name=sg_board_tie
    if [ ! -x "$RUNNER" ]; then
        emit "fixture=$name device=refused frame=60 result=soft reason=no-runner"
        return 0
    fi
    "$RUNNER" "$FIXTURES/$name.sg" --machine sg1000 --region ntsc-u --video-mode sms \
        --frames 60 >/dev/null 2>"$SCRATCH/tie.err" && rc=0 || rc=$?
    detail=$(clean <"$SCRATCH/tie.err")
    command="cogmaster-run --machine sg1000 --region ntsc-u --video-mode sms --frames 60 $name.sg"
    case "$rc" in
    0) emit "fixture=$name device=refused frame=60 result=loaded reason=tie-accepted command=\"$command\" exit=$rc detail=$detail" ;;
    77) emit "fixture=$name device=refused frame=60 result=refused reason=COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD command=\"$command\" exit=$rc detail=$detail" ;;
    *) emit "fixture=$name device=refused frame=60 result=soft reason=runner-error command=\"$command\" exit=$rc detail=$detail" ;;
    esac
}

run_lane() {
    : >"$REPORT/report.txt"
    if ! write_softlist; then
        # The softlist needs the CRC and SHA-1 tools; without them the board
        # fixtures are soft lines and the plain and Game Gear fixtures can
        # still compare.
        softlist=no
    else
        softlist=yes
    fi
    fixture_list >"$SCRATCH/fixtures.txt" || return 1
    while read -r file kind slot machine; do
        if [ "$kind" = board ] && [ "$softlist" != yes ]; then
            emit "fixture=${file%.*} device=slot-$slot frame=60 result=soft reason=no-softlist"
        else
            run_one "$file" "$kind" "$slot" "$machine"
        fi
    done <"$SCRATCH/fixtures.txt"
    run_tie
    cat "$REPORT/report.txt"
}

# Proves the softlist shape and both soft lines without a real emulator.
self_test() {
    SCRATCH=$(mktemp -d) || return 1
    trap 'rm -rf "$SCRATCH"' EXIT
    REPORT=$SCRATCH/report FIXTURES=$SCRATCH/fixtures
    mkdir -p "$REPORT" "$FIXTURES" || return 1
    for name in sg_modes_g1 sg_modes_g2 sg_modes_text sg_modes_multi \
        sg_board_castle sg_board_othello sg_board_dahjee_a sg_board_dahjee_b sg_board_scan; do
        dd if=/dev/zero of="$FIXTURES/$name.sg" bs=32768 count=1 2>/dev/null || return 1
    done
    dd if=/dev/zero of="$FIXTURES/boot_to_play.gg" bs=32768 count=1 2>/dev/null || return 1
    if ! write_softlist; then
        echo "mame-report self-test: the generated softlist failed" >&2
        return 1
    fi
    list=$SCRATCH/hash/sg1000.xml
    lines=$(grep -c 'feature name="slot"' "$list")
    slots=$(sed -n 's/.*<feature name="slot" value="\([a-z_]*\)".*/\1/p' "$list" | sort -u | wc -l | tr -d ' ')
    if [ "$lines" -ne 5 ] || [ "$slots" -ne 4 ] ||
        ! grep -q 'crc="[0-9a-f]\{8\}"' "$list" ||
        ! grep -q 'sha1="[0-9a-f]\{40\}"' "$list"; then
        echo "mame-report self-test: the softlist has the wrong slot or digest lines" >&2
        return 1
    fi
    # The lane must attempt the owned Game Gear image, not only the SG-1000 rows.
    if ! fixture_list | grep -q '^boot_to_play\.gg gg - gg$'; then
        echo "mame-report self-test: the fixture list does not name the Game Gear image" >&2
        return 1
    fi
    : >"$REPORT/report.txt"
    MAME=/nonexistent/mame
    run_one sg_modes_g1.sg plain - sg1000
    grep -q 'result=soft reason=no-mame' "$REPORT/report.txt" || {
        echo "mame-report self-test: no soft line for a missing MAME executable" >&2
        return 1
    }
    # The Game Gear row takes the same soft path when MAME is missing, and its
    # report id is the image's stem.
    : >"$REPORT/report.txt"
    run_one boot_to_play.gg gg - gg
    grep -q 'fixture=boot_to_play device=cart frame=60 result=soft reason=no-mame' "$REPORT/report.txt" || {
        echo "mame-report self-test: no soft line for the Game Gear row without MAME" >&2
        return 1
    }
    stub=$SCRATCH/mame-stub
    printf '#!/bin/sh\nexit 0\n' >"$stub"
    chmod +x "$stub"
    MAME=$stub
    CONVERT=/nonexistent/convert
    : >"$REPORT/report.txt"
    run_one sg_modes_g1.sg plain - sg1000
    grep -q 'result=soft reason=no-convert' "$REPORT/report.txt" || {
        echo "mame-report self-test: no soft line for a missing converter" >&2
        return 1
    }
    # The Game Gear comparison path must hand the comparator both --palette
    # rgb444 and --width 160. A stub comparator fails unless both are present,
    # so a dropped flag turns this row into a written error, not a match.
    gg_mame=$SCRATCH/mame-gg-stub
    printf '#!/bin/sh\nmkdir -p snap-boot_to_play && printf x > snap-boot_to_play/final.png\n' > "$gg_mame"
    gg_convert=$SCRATCH/convert-gg-stub
    printf '#!/bin/sh\nfor a in "$@"; do\n  case $a in RGB:*) : > "${a#RGB:}" ;; esac\ndone\n' > "$gg_convert"
    gg_runner=$SCRATCH/runner-gg-stub
    printf '#!/bin/sh\nexit 0\n' > "$gg_runner"
    gg_compare=$SCRATCH/compare-gg-stub
    printf '#!/bin/sh\np=0 r=0 w=0 n=0\nfor a in "$@"; do\n  case $a in\n    --palette) p=1 ;;\n    rgb444) r=1 ;;\n    --width) w=1 ;;\n    160) n=1 ;;\n  esac\ndone\n[ "$p" -eq 1 ] && [ "$r" -eq 1 ] && [ "$w" -eq 1 ] && [ "$n" -eq 1 ] || exit 3\n' > "$gg_compare"
    chmod +x "$gg_mame" "$gg_convert" "$gg_runner" "$gg_compare"
    MAME=$gg_mame CONVERT=$gg_convert RUNNER=$gg_runner MAME_COMPARE=$gg_compare
    : >"$REPORT/report.txt"
    run_one boot_to_play.gg gg - gg
    grep -q 'fixture=boot_to_play device=cart frame=60 result=match' "$REPORT/report.txt" || {
        echo "mame-report self-test: the Game Gear row did not pass --palette rgb444 --width 160" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }
    # The tie line follows the runner's exit status: a stub runner covers the
    # refusal (77), the regression that loads the tie (0) and any other failure.
    dd if=/dev/zero of="$FIXTURES/sg_board_tie.sg" bs=32768 count=1 2>/dev/null || return 1
    tie_case() {
        printf '#!/bin/sh\nexit %s\n' "$1" >"$SCRATCH/runner"
        chmod +x "$SCRATCH/runner"
        RUNNER=$SCRATCH/runner
        : >"$REPORT/report.txt"
        run_tie
        grep -q "fixture=sg_board_tie device=refused frame=60 $2" "$REPORT/report.txt" || {
            echo "mame-report self-test: the tie line for exit $1 is not $2" >&2
            return 1
        }
    }
    tie_case 77 "result=refused reason=COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD"
    tie_case 0 "result=loaded reason=tie-accepted"
    tie_case 5 "result=soft reason=runner-error"
    # A missing fixture is a soft line, not an abort under set -e, so the lane
    # keeps writing the rows after it.
    rm -f "$FIXTURES/boot_to_play.gg"
    : >"$REPORT/report.txt"
    run_one boot_to_play.gg gg - gg
    grep -q 'fixture=boot_to_play device=cart frame=60 result=soft reason=no-fixture' "$REPORT/report.txt" || {
        echo "mame-report self-test: a missing Game Gear fixture did not become a soft line" >&2
        return 1
    }
    echo "mame-report self-test: softlist slots, missing MAME, missing converter, the Game Gear palette wiring, tie exits and a missing fixture pass"
    return 0
}

if [ "$#" -eq 1 ] && [ "$1" = --self-test ]; then
    self_test
    exit $?
fi
if [ "$#" -ne 4 ]; then
    echo "usage: mame-report.sh MAME FIXTURES RUNNER REPORT_DIR" >&2
    exit 2
fi
MAME=$(abs_path "$1") FIXTURES=$(abs_path "$2") RUNNER=$(abs_path "$3") REPORT=$4
mkdir -p "$REPORT"
SCRATCH=$(mktemp -d) || exit 1
trap 'rm -rf "$SCRATCH"' EXIT INT TERM HUP
run_lane
exit 0
