#!/bin/sh
# The report-only MAME comparison lane: run the released MAME binary over every
# owned SG-1000, Master System and Game Gear image in the fixture directory, run
# the same image through cogmaster-run, and compare every dot. The SG-1000 rows
# map both pictures to the TMS9918A palette; a Game Gear row uses MAME's
# gamegear driver at 160x144 with the rgb444 palette. A Master System row uses
# MAME's sg1000m3 driver -- the Mark III, the only no-BIOS 315-5124 machine --
# because every MAME SMS machine loads a Sega BIOS this project may not fetch.
# Its 268x224 screen is cropped to the core's 256x192 active area and compared
# under the six-bit sms palette. Every line names its reference, and every SMS
# line says the reference is the Mark III in Japan, so the substitution is
# visible wherever the result is read.
#
# It writes one line per image to REPORT_DIR/report.txt and always exits 0.
#
#   scripts/mame-report.sh MAME FIXTURES RUNNER REPORT_DIR
#   scripts/mame-report.sh --list FIXTURES
#   scripts/mame-report.sh --self-test
#
# Fault prevented: an external emulator's picture drifting from the core's
# unseen, and a lane whose own tooling failure turns the nightly queue red. A
# missing binary or converter, a MAME usage error, a wrong geometry and a
# comparator read or size error each become a written report line; no
# comparison result is an exit status.
#
# The fixture matrix lives in tests/oracle/fixtures.txt: a row overrides a
# fixture's extension defaults, and a fixture with no row keeps them. MATRIX
# overrides the path (the self-test uses a temporary matrix).
#
# Board fixtures mount the real board slot device, mirrored from the pinned
# hash/sg1000.xml (slot feature: castle, othello, dahjee_typea, dahjee_typeb)
# through a generated local software list installed as hash/sg1000.xml. The
# five mapper fixtures mount their cartridge mapper the same way, through a
# generated hash/sms.xml (slot feature: rom, codemasters, 4pak, korean,
# zemina), because MAME selects an SMS mapper only from a software list
# feature, never from the -cart argument. This script reads no emulator source.
#
# Environment:
#   MAME_COMPARE          comparator binary (default build/mame_compare)
#   MAME_REPORT_CONVERT   ImageMagick convert (default convert)
#   MAME_REPORT_ZIP       zip (default zip)
#   MAME_REPORT_TIMEOUT   seconds one MAME run may take (default 45)
#   MATRIX                fixture matrix (default tests/oracle/fixtures.txt)
set -eu

# On macOS a MAME run with -video none still opens as an app and takes the focus.
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MATRIX=${MATRIX:-$SCRIPT_DIR/../tests/oracle/fixtures.txt}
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

# The five compared board fixtures and the five mapper fixtures, with the slot
# device the pinned softlists name and the RAM dataarea size the board list
# declares. The tie image is not here: the core refuses it, so there is no core
# frame to compare.
write_softlist() {
    hashdir=$SCRATCH/hash
    romdir=$SCRATCH/roms
    mkdir -p "$hashdir" "$romdir" || return 1
    # shellcheck disable=SC2086 # the five owned board images, fixed names
    (cd "$FIXTURES" && "$ZIP" -q -X -j "$romdir/sg1000.zip" \
        sg_board_castle.sg sg_board_othello.sg sg_board_dahjee_a.sg \
        sg_board_dahjee_b.sg sg_board_scan.sg) || return 1
    # shellcheck disable=SC2086 # the five owned mapper images, fixed names
    (cd "$FIXTURES" && "$ZIP" -q -X -j "$romdir/sms.zip" \
        mapper_sega.sms mapper_codemasters.sms mapper_hes_4pak.sms \
        mapper_korean.sms mapper_zemina.sms) || return 1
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
    {
        echo '<?xml version="1.0" encoding="UTF-8"?>'
        echo '<!DOCTYPE softwarelist SYSTEM "softwarelist.dtd">'
        echo '<softwarelist name="sms" description="cogmaster owned mapper fixtures">'
        for spec in \
            'mapper_sega rom' \
            'mapper_codemasters codemasters' \
            'mapper_hes_4pak 4pak' \
            'mapper_korean korean' \
            'mapper_zemina zemina'; do
            set -- $spec
            name=$1 mapper=$2
            size=$(wc -c <"$FIXTURES/$name.sms" | tr -d ' ')
            crc=$(crc32_of "$FIXTURES/$name.sms") || return 1
            sha1=$(sha1_of "$FIXTURES/$name.sms") || return 1
            echo "  <software name=\"$name\">"
            echo "    <description>$name</description>"
            echo '    <year>1986</year>'
            echo '    <publisher>cogmaster fixture</publisher>'
            echo '    <part name="cart" interface="sms_cart">'
            echo "      <feature name=\"slot\" value=\"$mapper\"/>"
            echo "      <dataarea name=\"rom\" size=\"$size\">"
            echo "        <rom name=\"$name.sms\" size=\"$size\" crc=\"$crc\" sha1=\"$sha1\" offset=\"0\"/>"
            echo '      </dataarea>'
            echo '    </part>'
            echo '  </software>'
        done
        echo '</softwarelist>'
    } >"$hashdir/sms.xml"
}

# MAME 0.289 takes no -snapshot option, but the released man page says that
# -seconds_to_run writes a screenshot called final.png to the game's snapshot
# directory on exit. That is the picture to compare: a static fixture's final
# frame is the frame the runner's --png 60 writes.
mame_detail() { tr -d '\r' | grep -viE 'ALSA lib|winediag|err:module' | clean; }

# Every image the lane is given: each regular .sg, .sms and .gg file in the
# directory, sorted under LC_ALL=C, so a newly built image is never missed.
enumerate() {
    _dir=$1
    {
        for _f in "$_dir"/*.sg "$_dir"/*.sms "$_dir"/*.gg; do
            if [ -f "$_f" ]; then
                basename "$_f"
            fi
        done
    } | LC_ALL=C sort
}

# The resolved row for FILE: extension defaults overlaid with the matrix row
# whose first column is the file name. Prints
#   file machine video region tv lines slot class
# A row may stop early; a missing column keeps its default.
resolve() {
    _file=$1
    _matrix=$MATRIX
    [ -f "$_matrix" ] || _matrix=/dev/null
    awk -F'\t' -v f="$_file" -v m="$_matrix" '
        BEGIN {
            if (f ~ /\.sg$/)       { cls = "picture"; mach = "sg"; vid = "sms"; reg = "export"; tv = "ntsc"; lines = 192; slot = "none" }
            else if (f ~ /\.sms$/) { cls = "picture"; mach = "sms"; vid = "sms"; reg = "export"; tv = "ntsc"; lines = 192; slot = "none" }
            else if (f ~ /\.gg$/)  { cls = "picture"; mach = "gg"; vid = "gg"; reg = "export"; tv = "ntsc"; lines = 192; slot = "none" }
            else exit 1
            while ((getline line < m) > 0) {
                if (line ~ /^#/ || line == "") continue
                n = split(line, a, "\t")
                if (a[1] != f) continue
                if (n >= 2 && a[2] != "") cls = a[2]
                if (n >= 3 && a[3] != "") mach = a[3]
                if (n >= 4 && a[4] != "") vid = a[4]
                if (n >= 5 && a[5] != "") reg = a[5]
                if (n >= 6 && a[6] != "") tv = a[6]
                if (n >= 7 && a[7] != "") lines = a[7]
                if (n >= 8 && a[8] != "") slot = a[8]
            }
            close(m)
            printf "%s %s %s %s %s %s %s %s\n", f, mach, vid, reg, tv, lines, slot, cls
        }
    '
}

# The resolved listing, with no MAME, converter or runner needed.
list_rows() {
    enumerate "$1" | while IFS= read -r _file; do
        resolve "$_file"
    done
}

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

# The report-line prefix every result shares: lane, fixture, machine, region,
# tv, frame, reference, reference_region, device and class. detail= is last on
# every line that has one, so an external message cannot forge a token.
line_prefix() {
    _file=$1 _video=$2 _machine=$3 _region=$4 _tv=$5 _slot=$6 _class=$7
    _stem=${_file%.*}
    case $_machine in
    sg) _ref=sg1000; _refreg=export ;;
    gg) _ref=gamegear; _refreg=export ;;
    *)  _ref=sg1000m3-mark3; _refreg=japan ;;
    esac
    if [ "$_class" = refused ]; then
        _dev=refused
    elif [ "$_slot" != none ]; then
        _dev="slot-$_slot"
    else
        _dev=cart
    fi
    printf 'lane=mame fixture=%s machine=%s video=%s region=%s tv=%s frame=60 reference=%s reference_region=%s device=%s class=%s' \
        "$_stem" "$_machine" "$_video" "$_region" "$_tv" "$_ref" "$_refreg" "$_dev" "$_class"
}

# Compare one image. FILE is the fixture filename, MACHINE the ledger token,
# VIDEO sms or gg, REGION export or japan, TV ntsc or pal, LINES the visible
# height, SLOT a MAME cart slot option (none for the plain cart), and CLASS
# picture, diagnostic or refused.
run_one() {
    file=$1 machine=$2 video=$3 region=$4 tv=$5 lines=$6 slot=$7 class=$8
    stem=${file%.*}
    prefix=$(line_prefix "$file" "$video" "$machine" "$region" "$tv" "$slot" "$class")
    # A missing fixture is a report line, not an abort under set -e, so the rows
    # after it still appear and the report never ends mid-lane.
    if [ ! -f "$FIXTURES/$file" ]; then
        emit "$prefix result=soft reason=no-fixture"
        return 0
    fi
    if [ ! -x "$MAME" ]; then
        emit "$prefix result=soft reason=no-mame"
        return 0
    fi
    if ! have "$CONVERT"; then
        emit "$prefix result=soft reason=no-convert"
        return 0
    fi
    rmachine=$(runner_machine "$machine")
    cregion=$(core_region "$region")
    snapname=snap-$file
    snap=$SCRATCH/$snapname
    rm -rf "$snap"
    mkdir -p "$snap"
    cp "$FIXTURES/$file" "$SCRATCH/$file"
    # A raw cartridge is loaded under the extension MAME's slot accepts.
    cp "$FIXTURES/$file" "$SCRATCH/$stem.bin"
    # Each MAME run is bounded, so one jammed run cannot hold the lane open.
    TO=
    if have timeout; then
        TO="timeout -k 5 ${MAME_REPORT_TIMEOUT:-45}"
    fi
    # The released binary is a Windows program: a Unix absolute path reaches it
    # as a drive-relative one, so run from the scratch directory and name every
    # output relatively.
    if [ "$machine" = sg ] && [ "$slot" != none ]; then
        # The board device comes from the generated softlist.
        # shellcheck disable=SC2086 # fixed option words
        (cd "$SCRATCH" && $TO "$MAME" sg1000 -cart "sg1000:$stem" -hashpath hash \
            -rompath roms -video none -sound none -seconds_to_run 1 \
            -snapsize 256x192 -snapshot_directory "$snapname") \
            >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
            emit "$prefix result=soft reason=mame-error detail=$(mame_detail <"$SCRATCH/mame.err")"
            return 0
        }
    elif [ "$machine" = sg ]; then
        # shellcheck disable=SC2086 # fixed option words
        (cd "$SCRATCH" && $TO "$MAME" sg1000 -cart "$stem.bin" -video none -sound none \
            -seconds_to_run 1 -snapsize 256x192 -snapshot_directory "$snapname") \
            >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
            emit "$prefix result=soft reason=mame-error detail=$(mame_detail <"$SCRATCH/mame.err")"
            return 0
        }
    elif [ "$machine" = sms ] || [ "$machine" = sms1 ]; then
        # The Mark III: 268x224 NTSC, 268x240 PAL. A 192-line display sits at
        # visible row 16 of the 224-line screen.
        snapsize=268x224
        if [ "$lines" = 240 ]; then
            snapsize=268x240
        fi
        cartarg=$stem.bin
        listargs=
        if [ "$slot" != none ]; then
            # MAME selects an SMS mapper only from a software list feature, so
            # the mapper rows load through the generated hash/sms.xml.
            cartarg="sms:$stem"
            listargs="-hashpath hash -rompath roms"
        fi
        # shellcheck disable=SC2086 # fixed option words, or nothing
        (cd "$SCRATCH" && $TO "$MAME" sg1000m3 -cart "$cartarg" $listargs -video none -sound none \
            -seconds_to_run 1 -snapsize "$snapsize" -snapshot_directory "$snapname") \
            >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
            emit "$prefix result=soft reason=mame-error detail=$(mame_detail <"$SCRATCH/mame.err")"
            return 0
        }
    else
        # The Game Gear driver at 160x144, in its own and in SMS video mode.
        # shellcheck disable=SC2086 # fixed option words
        (cd "$SCRATCH" && $TO "$MAME" gamegear -cart "$stem.bin" -video none -sound none \
            -seconds_to_run 1 -snapsize 160x144 -snapshot_directory "$snapname") \
            >"$SCRATCH/mame.out" 2>"$SCRATCH/mame.err" || {
            emit "$prefix result=soft reason=mame-error detail=$(mame_detail <"$SCRATCH/mame.err")"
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
    if [ -z "${shot:-}" ] || [ ! -s "$shot" ]; then
        emit "$prefix result=soft reason=no-snapshot detail=$(cat "$SCRATCH/mame.out" "$SCRATCH/mame.err" 2>/dev/null | mame_detail)"
        return 0
    fi
    core_png=$SCRATCH/core-$stem.png
    case "$machine:$video" in
    sg:sms) core_args="--machine sg1000 --video-mode sms" ;;
    sms:sms | sms1:sms) core_args="--machine $machine --video-mode sms" ;;
    gg:gg) core_args="--machine gg --video-mode gg" ;;
    gg:sms) core_args="--machine gg --video-mode sms" ;;
    *)
        emit "$prefix result=soft reason=core-refused detail=unknown-machine-profile"
        return 0
        ;;
    esac
    # shellcheck disable=SC2086 # fixed option words
    if ! "$RUNNER" "$FIXTURES/$file" $core_args --region "$cregion" --frames 60 \
        --png "60:$core_png" >/dev/null 2>"$SCRATCH/core.err"; then
        emit "$prefix result=soft reason=core-refused detail=$(clean <"$SCRATCH/core.err")"
        return 0
    fi
    mame_raw=$SCRATCH/mame-$stem.rgb
    core_raw=$SCRATCH/core-$stem.rgb
    case "$machine:$video" in
    sg:sms)
        if ! "$CONVERT" "$shot" -depth 8 "RGB:$mame_raw" 2>"$SCRATCH/convert.err" ||
            ! "$CONVERT" "$core_png" -depth 8 "RGB:$core_raw" 2>>"$SCRATCH/convert.err"; then
            emit "$prefix result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
            return 0
        fi
        width=256 height=192 compare_args=
        ;;
    sms:sms | sms1:sms)
        case "$lines" in
        224) crop=256x224+2+0 height=224 ;;
        240) crop=256x240+2+0 height=240 ;;
        *) crop=256x192+2+16 height=192 ;;
        esac
        if ! "$CONVERT" "$shot" -crop "$crop" +repage -depth 8 "RGB:$mame_raw" 2>"$SCRATCH/convert.err" ||
            ! "$CONVERT" "$core_png" -depth 8 "RGB:$core_raw" 2>>"$SCRATCH/convert.err"; then
            emit "$prefix result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
            return 0
        fi
        width=256 compare_args="--palette sms --width 256"
        ;;
    gg:gg)
        if ! "$CONVERT" "$shot" -depth 8 "RGB:$mame_raw" 2>"$SCRATCH/convert.err" ||
            ! "$CONVERT" "$core_png" -depth 8 "RGB:$core_raw" 2>>"$SCRATCH/convert.err"; then
            emit "$prefix result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
            return 0
        fi
        width=160 height=144 compare_args="--palette rgb444 --width 160"
        ;;
    gg:sms)
        # The core draws 256x192; its own Game Gear crop is 160x144 at 48,24.
        if ! "$CONVERT" "$shot" -depth 8 "RGB:$mame_raw" 2>"$SCRATCH/convert.err" ||
            ! "$CONVERT" "$core_png" -crop 160x144+48+24 +repage -depth 8 "RGB:$core_raw" 2>>"$SCRATCH/convert.err"; then
            emit "$prefix result=soft reason=no-raw-rgb detail=$(clean <"$SCRATCH/convert.err")"
            return 0
        fi
        width=160 height=144 compare_args="--palette rgb444 --width 160"
        ;;
    *)
        emit "$prefix result=soft reason=no-raw-rgb detail=unknown-machine-profile"
        return 0
        ;;
    esac
    # Before comparing, check each raw file is exactly the expected byte count;
    # a mismatch is a written soft line, never a false divergence.
    want=$((width * height * 3))
    got_mame=$(wc -c <"$mame_raw" | tr -d ' ')
    got_core=$(wc -c <"$core_raw" | tr -d ' ')
    if [ "$got_mame" -ne "$want" ] || [ "$got_core" -ne "$want" ]; then
        emit "$prefix result=soft reason=geometry detail=mame=$got_mame core=$got_core want=$want"
        return 0
    fi
    # shellcheck disable=SC2086 # fixed option words, or nothing
    out=$("$MAME_COMPARE" $compare_args "$mame_raw" "$core_raw" 2>&1) && {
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

# The tie image is expected to be refused by the core, so MAME is never run for
# it: the reported result follows the runner's actual exit status, so a
# regression that loads the tie (exit 0) or fails another way is not written
# down as a refusal.
run_tie() {
    file=$1 video=$2 machine=$3 region=$4 tv=$5 slot=$6 class=$7
    prefix=$(line_prefix "$file" "$video" "$machine" "$region" "$tv" "$slot" "$class")
    rmachine=$(runner_machine "$machine")
    cregion=$(core_region "$region")
    if [ ! -f "$FIXTURES/$file" ]; then
        emit "$prefix result=soft reason=no-fixture"
        return 0
    fi
    if [ ! -x "$RUNNER" ]; then
        emit "$prefix result=soft reason=no-runner"
        return 0
    fi
    "$RUNNER" "$FIXTURES/$file" --machine "$rmachine" --region "$cregion" --video-mode sms \
        --frames 60 >/dev/null 2>"$SCRATCH/tie.err" && rc=0 || rc=$?
    detail=$(clean <"$SCRATCH/tie.err")
    command="cogmaster-run --machine $rmachine --region $cregion --video-mode sms --frames 60 $file"
    case "$rc" in
    0) emit "$prefix result=loaded reason=tie-accepted command=\"$command\" exit=$rc detail=$detail" ;;
    77) emit "$prefix result=refused reason=COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD command=\"$command\" exit=$rc detail=$detail" ;;
    *) emit "$prefix result=soft reason=runner-error command=\"$command\" exit=$rc detail=$detail" ;;
    esac
}

run_lane() {
    : >"$REPORT/report.txt"
    if ! write_softlist; then
        # The softlist needs the CRC and SHA-1 tools; without them the board
        # fixtures are soft lines and the other images can still compare.
        softlist=no
    else
        softlist=yes
    fi
    enumerate "$FIXTURES" >"$SCRATCH/fixtures.txt" || return 1
    while IFS= read -r file; do
        # shellcheck disable=SC2046 # resolve prints space-free fields
        set -- $(resolve "$file")
        machine=$2 video=$3 region=$4 tv=$5 lines=$6 slot=$7 class=$8
        if [ "$class" = refused ]; then
            run_tie "$file" "$video" "$machine" "$region" "$tv" "$slot" "$class"
        elif [ "$slot" != none ] && [ "$softlist" != yes ]; then
            prefix=$(line_prefix "$file" "$video" "$machine" "$region" "$tv" "$slot" "$class")
            emit "$prefix result=soft reason=no-softlist"
        else
            run_one "$file" "$machine" "$video" "$region" "$tv" "$lines" "$slot" "$class"
        fi
    done <"$SCRATCH/fixtures.txt"
    cat "$REPORT/report.txt"
}

# Proves the enumeration, the matrix overlay, the report grammar and every soft
# path without a real emulator.
self_test() {
    SCRATCH=$(mktemp -d) || return 1
    trap 'rm -rf "$SCRATCH"' EXIT
    REPORT=$SCRATCH/report FIXTURES=$SCRATCH/fixtures MATRIX=$SCRATCH/matrix.txt
    mkdir -p "$REPORT" "$FIXTURES" || return 1
    for name in sg_modes_g1 sg_board_castle sg_board_othello sg_board_dahjee_a \
        sg_board_dahjee_b sg_board_scan; do
        dd if=/dev/zero of="$FIXTURES/$name.sg" bs=32768 count=1 2>/dev/null || return 1
    done
    dd if=/dev/zero of="$FIXTURES/plain.sg" bs=32768 count=1 2>/dev/null || return 1
    dd if=/dev/zero of="$FIXTURES/plain.sms" bs=32768 count=1 2>/dev/null || return 1
    dd if=/dev/zero of="$FIXTURES/plain.gg" bs=32768 count=1 2>/dev/null || return 1
    dd if=/dev/zero of="$FIXTURES/boot_to_play.gg" bs=32768 count=1 2>/dev/null || return 1
    dd if=/dev/zero of="$FIXTURES/sg_board_tie.sg" bs=32768 count=1 2>/dev/null || return 1
    dd if=/dev/zero of="$FIXTURES/probe.sms" bs=32768 count=1 2>/dev/null || return 1
    for name in mapper_sega mapper_codemasters mapper_hes_4pak mapper_korean \
        mapper_zemina; do
        dd if=/dev/zero of="$FIXTURES/$name.sms" bs=32768 count=1 2>/dev/null || return 1
    done
    # The self-test's own matrix: one override row and one refused row.
    printf 'plain.sms\t\tsms1\nprobe.sms\t\tsms1\t\tjapan\t\t224\nsg_board_tie.sg\trefused\n' >"$MATRIX"

    # A separate listing directory holds one .sg, one .sms and one .gg, so the
    # enumeration, the defaults, the override and the refused row are counted
    # without the softlist fixtures.
    LISFIX=$SCRATCH/list-fixtures
    mkdir -p "$LISFIX" || return 1
    for name in plain.sg plain.sms plain.gg probe.sms sg_board_tie.sg; do
        dd if=/dev/zero of="$LISFIX/$name" bs=32768 count=1 2>/dev/null || return 1
    done
    : >"$LISFIX/junk.bin"
    : >"$LISFIX/junk.o"
    : >"$LISFIX/junk.link"

    # The enumeration skips the .bin/.o/.link files, and the matrix overrides
    # machine, region and lines for its stem.
    rows=$(list_rows "$LISFIX")
    if [ "$(printf '%s\n' "$rows" | grep -c .)" -ne 5 ]; then
        echo "mame-report self-test: the listing did not print five images" >&2
        printf '%s\n' "$rows" >&2
        return 1
    fi
    for want in \
        'plain.sg sg sms export ntsc 192 none picture' \
        'plain.sms sms1 sms export ntsc 192 none picture' \
        'plain.gg gg gg export ntsc 192 none picture' \
        'probe.sms sms1 sms japan ntsc 224 none picture' \
        'sg_board_tie.sg sg sms export ntsc 192 none refused'; do
        if ! printf '%s\n' "$rows" | grep -qxF "$want"; then
            echo "mame-report self-test: the listing lacks '$want'" >&2
            printf '%s\n' "$rows" >&2
            return 1
        fi
    done
    if printf '%s\n' "$rows" | grep -q 'junk'; then
        echo "mame-report self-test: a skipped extension appeared in the listing" >&2
        return 1
    fi

    # The generated softlist keeps its five slot rows and digests.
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
    # The mapper list carries the five cartridge mapper features MAME accepts.
    mlist=$SCRATCH/hash/sms.xml
    mlines=$(grep -c 'feature name="slot"' "$mlist")
    mslots=$(sed -n 's/.*<feature name="slot" value="\([a-z0-9_]*\)".*/\1/p' "$mlist" | sort -u | wc -l | tr -d ' ')
    if [ "$mlines" -ne 5 ] || [ "$mslots" -ne 5 ] ||
        ! grep -q 'value="codemasters"' "$mlist" || ! grep -q 'value="4pak"' "$mlist"; then
        echo "mame-report self-test: the mapper softlist has the wrong slot lines" >&2
        return 1
    fi

    # A missing MAME names every grammar field, including the Mark III
    # reference on an SMS row and the sg1000 reference on an SG row.
    : >"$REPORT/report.txt"
    MAME=/nonexistent/mame
    run_one plain.sg sg sms export ntsc 192 none picture
    grep -qxF 'lane=mame fixture=plain machine=sg video=sms region=export tv=ntsc frame=60 reference=sg1000 reference_region=export device=cart class=picture result=soft reason=no-mame' "$REPORT/report.txt" || {
        echo "mame-report self-test: the SG grammar line is incomplete" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }
    : >"$REPORT/report.txt"
    run_one plain.sms sms sms export ntsc 192 none picture
    grep -qxF 'lane=mame fixture=plain machine=sms video=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=soft reason=no-mame' "$REPORT/report.txt" || {
        echo "mame-report self-test: the SMS grammar line is incomplete" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # A missing converter is a written soft line.
    stub=$SCRATCH/mame-stub
    printf '#!/bin/sh\nexit 0\n' >"$stub"
    chmod +x "$stub"
    MAME=$stub
    CONVERT=/nonexistent/convert
    : >"$REPORT/report.txt"
    run_one plain.sg sg sms export ntsc 192 none picture
    grep -qxF 'lane=mame fixture=plain machine=sg video=sms region=export tv=ntsc frame=60 reference=sg1000 reference_region=export device=cart class=picture result=soft reason=no-convert' "$REPORT/report.txt" || {
        echo "mame-report self-test: no soft line for a missing converter" >&2
        return 1
    }

    # The SMS row must crop MAME's 268x224 snapshot at 256x192+2+16 and hand
    # the comparator --palette sms --width 256. The stubs refuse a wrong crop
    # or a dropped flag, so a regression is a written error, not a match.
    sms_mame=$SCRATCH/mame-sms-stub
    printf '#!/bin/sh\ndir=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  -snapshot_directory) dir=$2; shift 2 ;;\n  *) shift ;;\n  esac\ndone\n[ -n "$dir" ] && [ "$SDL_VIDEODRIVER$SDL_AUDIODRIVER" = dummydummy ] || exit 1\nmkdir -p "$dir" && printf x > "$dir/final.png"\n' >"$sms_mame"
    sms_convert=$SCRATCH/convert-sms-stub
    printf '#!/bin/sh\nout=\ncrop=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  -crop) crop=$2; shift 2 ;;\n  RGB:*) out=${1#RGB:}; shift ;;\n  *) shift ;;\n  esac\ndone\nif [ -n "$crop" ] && [ "$crop" != 256x192+2+16 ]; then\n  echo "wrong crop $crop" >&2\n  exit 1\nfi\ndd if=/dev/zero of="$out" bs=147456 count=1 2>/dev/null\n' >"$sms_convert"
    sms_runner=$SCRATCH/runner-sms-stub
    printf '#!/bin/sh\nfor a in "$@"; do\n  case $a in\n  60:*) printf x > "${a#60:}" ;;\n  esac\ndone\nexit 0\n' >"$sms_runner"
    sms_compare=$SCRATCH/compare-sms-stub
    printf '#!/bin/sh\np=\nw=\nprev=\nfor a in "$@"; do\n  case $a in\n  sms) [ "$prev" = --palette ] && p=$a ;;\n  256) [ "$prev" = --width ] && w=$a ;;\n  esac\n  prev=$a\ndone\n[ "$p" = sms ] && [ "$w" = 256 ] || exit 3\nexit 0\n' >"$sms_compare"
    chmod +x "$sms_mame" "$sms_convert" "$sms_runner" "$sms_compare"
    MAME=$sms_mame CONVERT=$sms_convert RUNNER=$sms_runner MAME_COMPARE=$sms_compare
    : >"$REPORT/report.txt"
    run_one plain.sms sms sms export ntsc 192 none picture
    grep -qxF 'lane=mame fixture=plain machine=sms video=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match' "$REPORT/report.txt" || {
        echo "mame-report self-test: the SMS row did not crop at 256x192+2+16 or pass --palette sms --width 256" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # The first model (sms1) has no 224/240 height, so its rows run 192 lines:
    # the 192-line active area is compared at visible row 16, never soft-lined
    # as a geometry mismatch. The crop stub refuses any other crop.
    : >"$REPORT/report.txt"
    run_one plain.sms sms1 sms export ntsc 192 none picture
    grep -qxF 'lane=mame fixture=plain machine=sms1 video=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match' "$REPORT/report.txt" || {
        echo "mame-report self-test: the sms1 192-line row was not compared at 256x192+2+16" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # A mapper row loads through the generated sms software list: the stub
    # refuses the old comma form and a missing -hashpath/-rompath, so a
    # regression is a written mame-error line and this control fails.
    mapper_mame=$SCRATCH/mame-mapper-stub
    printf '#!/bin/sh\ndir=\ncart=\nhash=\nrom=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  -cart) cart=$2; shift 2 ;;\n  -hashpath) hash=$2; shift 2 ;;\n  -rompath) rom=$2; shift 2 ;;\n  -snapshot_directory) dir=$2; shift 2 ;;\n  *) shift ;;\n  esac\ndone\ncase $cart in\n  sms:*) ;;\n  *) echo "mapper cart form $cart" >&2; exit 1 ;;\nesac\n[ "$hash" = hash ] && [ "$rom" = roms ] || { echo "mapper list path $hash $rom" >&2; exit 1; }\n[ -n "$dir" ] && [ "$SDL_VIDEODRIVER$SDL_AUDIODRIVER" = dummydummy ] || exit 1\nmkdir -p "$dir" && printf x > "$dir/final.png"\n' >"$mapper_mame"
    chmod +x "$mapper_mame"
    MAME=$mapper_mame CONVERT=$sms_convert RUNNER=$sms_runner MAME_COMPARE=$sms_compare
    : >"$REPORT/report.txt"
    run_one mapper_codemasters.sms sms sms export ntsc 192 codemasters picture
    grep -qxF 'lane=mame fixture=mapper_codemasters machine=sms video=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=slot-codemasters class=picture result=match' "$REPORT/report.txt" || {
        echo "mame-report self-test: the mapper row did not load through the sms software list" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # The Game Gear row still hands the comparator --palette rgb444 --width 160.
    gg_mame=$SCRATCH/mame-gg-stub
    printf '#!/bin/sh\ndir=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  -snapshot_directory) dir=$2; shift 2 ;;\n  *) shift ;;\n  esac\ndone\n[ -n "$dir" ] && [ "$SDL_VIDEODRIVER$SDL_AUDIODRIVER" = dummydummy ] || exit 1\nmkdir -p "$dir" && printf x > "$dir/final.png"\n' >"$gg_mame"
    gg_convert=$SCRATCH/convert-gg-stub
    printf '#!/bin/sh\nout=\nfor a in "$@"; do\n  case $a in\n  RGB:*) out=${a#RGB:} ;;\n  esac\ndone\ndd if=/dev/zero of="$out" bs=69120 count=1 2>/dev/null\n' >"$gg_convert"
    gg_runner=$SCRATCH/runner-gg-stub
    printf '#!/bin/sh\nfor a in "$@"; do\n  case $a in\n  60:*) printf x > "${a#60:}" ;;\n  esac\ndone\nexit 0\n' >"$gg_runner"
    gg_compare=$SCRATCH/compare-gg-stub
    printf '#!/bin/sh\np=\nw=\nprev=\nfor a in "$@"; do\n  case $a in\n  rgb444) [ "$prev" = --palette ] && p=$a ;;\n  160) [ "$prev" = --width ] && w=$a ;;\n  esac\n  prev=$a\ndone\n[ "$p" = rgb444 ] && [ "$w" = 160 ] || exit 3\nexit 0\n' >"$gg_compare"
    chmod +x "$gg_mame" "$gg_convert" "$gg_runner" "$gg_compare"
    MAME=$gg_mame CONVERT=$gg_convert RUNNER=$gg_runner MAME_COMPARE=$gg_compare
    : >"$REPORT/report.txt"
    run_one boot_to_play.gg gg gg export ntsc 192 none picture
    grep -qxF 'lane=mame fixture=boot_to_play machine=gg video=gg region=export tv=ntsc frame=60 reference=gamegear reference_region=export device=cart class=picture result=match' "$REPORT/report.txt" || {
        echo "mame-report self-test: the Game Gear row did not pass --palette rgb444 --width 160" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # A geometry mismatch is a written soft line, not a divergence.
    geom_convert=$SCRATCH/convert-geom-stub
    printf '#!/bin/sh\nout=\nwhile [ "$#" -gt 0 ]; do\n  case $1 in\n  RGB:*) out=${1#RGB:}; shift ;;\n  *) shift ;;\n  esac\ndone\ndd if=/dev/zero of="$out" bs=10 count=1 2>/dev/null\n' >"$geom_convert"
    chmod +x "$geom_convert"
    MAME=$sms_mame CONVERT=$geom_convert RUNNER=$sms_runner MAME_COMPARE=$sms_compare
    : >"$REPORT/report.txt"
    run_one plain.sms sms sms export ntsc 192 none picture
    grep -q 'result=soft reason=geometry' "$REPORT/report.txt" || {
        echo "mame-report self-test: a geometry mismatch was not a soft line" >&2
        cat "$REPORT/report.txt" >&2
        return 1
    }

    # The tie line follows the runner's exit status: a stub runner covers the
    # refusal (77), the regression that loads the tie (0) and any other failure.
    tie_case() {
        printf '#!/bin/sh\nexit %s\n' "$1" >"$SCRATCH/runner"
        chmod +x "$SCRATCH/runner"
        RUNNER=$SCRATCH/runner
        : >"$REPORT/report.txt"
        run_tie sg_board_tie.sg sms sg export ntsc none refused
        grep -q "lane=mame fixture=sg_board_tie machine=sg video=sms region=export tv=ntsc frame=60 reference=sg1000 reference_region=export device=refused class=refused result=$2" "$REPORT/report.txt" || {
            echo "mame-report self-test: the tie line for exit $1 is not $2" >&2
            cat "$REPORT/report.txt" >&2
            return 1
        }
    }
    tie_case 77 "refused reason=COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD"
    tie_case 0 "loaded reason=tie-accepted"
    tie_case 5 "soft reason=runner-error"

    # A missing fixture is a soft line, not an abort under set -e, so the lane
    # keeps writing the rows after it.
    rm -f "$FIXTURES/plain.gg"
    : >"$REPORT/report.txt"
    run_one plain.gg gg gg export ntsc 192 none picture
    grep -qxF 'lane=mame fixture=plain machine=gg video=gg region=export tv=ntsc frame=60 reference=gamegear reference_region=export device=cart class=picture result=soft reason=no-fixture' "$REPORT/report.txt" || {
        echo "mame-report self-test: a missing Game Gear fixture did not become a soft line" >&2
        return 1
    }

    echo "mame-report self-test: enumeration and matrix overrides, the skipped extensions, the refused tie, the SMS palette and 256x192+2+16 crop wiring, the sms1 192-line row, the mapper software-list slot form, the Game Gear rgb444 wiring, the geometry guard, the full grammar and the tie exits pass"
    return 0
}

if [ "$#" -eq 1 ] && [ "$1" = --self-test ]; then
    self_test
    exit $?
fi
if [ "$#" -eq 2 ] && [ "$1" = --list ]; then
    list_rows "$2"
    exit 0
fi
if [ "$#" -ne 4 ]; then
    echo "usage: mame-report.sh MAME FIXTURES RUNNER REPORT_DIR" >&2
    echo "       mame-report.sh --list FIXTURES" >&2
    echo "       mame-report.sh --self-test" >&2
    exit 2
fi
MAME=$(abs_path "$1") FIXTURES=$(abs_path "$2") RUNNER=$(abs_path "$3") REPORT=$4
mkdir -p "$REPORT"
SCRATCH=$(mktemp -d) || exit 1
trap 'rm -rf "$SCRATCH"' EXIT INT TERM HUP
run_lane
exit 0
