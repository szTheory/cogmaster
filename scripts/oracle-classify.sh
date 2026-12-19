#!/bin/sh
# The oracle classifier: turn the lanes' report into ledger evidence and one
# rolling issue body. It reads the report grammar the MAME, GPGX and FluBBa
# lanes emit, keeps only parsed fields (lane, fixture, machine, video, region,
# tv, frame, class, result, first dot and reason) and never a raw detail or
# command text, so an external emulator's message cannot reach a public issue.
#
#   scripts/oracle-classify.sh LEDGER REPORT          print the candidate ledger
#   scripts/oracle-classify.sh --issue LEDGER REPORT  print the issue body
#   scripts/oracle-classify.sh --check LEDGER REPORT  print the ledger drift
#
# Fault prevented: an oracle result that is observed and then lost, a Game Gear
# line written into a Master System row, and a classifier that turns the queue
# red on a report it cannot read. Every form exits 0; unreadable input is a
# named stderr line and an unchanged ledger.
#
# The ledger is never parsed here: the candidate comes from the shared bounded
# parser's oracle mode, which appends only to a frame@ or boots@ row.
#
# Environment:
#   ORACLE_RUN_URL  the nightly run URL written into the issue body
#   ORACLE_SHA      the commit the run measured
#   ORACLE_EVENT    the event that started the run
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
COMMON=$SCRIPT_DIR/compat-common.sh

form=
case ${1:-} in
--issue | --check)
    form=$1
    shift
    ;;
esac
if [ "$#" -ne 2 ]; then
    echo "usage: oracle-classify.sh [--issue|--check] LEDGER REPORT" >&2
    exit 2
fi
LEDGER=$1 REPORT=$2
[ -f "$LEDGER" ] || { echo "oracle-classify: no ledger $LEDGER" >&2; exit 0; }

SCRATCH=$(mktemp -d) || { echo "oracle-classify: no scratch directory" >&2; exit 0; }
trap 'rm -rf "$SCRATCH"' EXIT INT TERM HUP
DELTA=$SCRATCH/delta.tsv
ROWS=$SCRATCH/rows.tsv
CANDIDATE=$SCRATCH/candidate.csv
ERR=$SCRATCH/err.txt
: >"$DELTA"
: >"$ROWS"

# Normalise the report into one row per line and one delta line per picture
# comparison. Only a line that starts with lane= is a report line: the
# workflow's wine-note lines never do, so an external emulator's stderr cannot
# forge ledger evidence. A line that names no result, or no machine, region or
# tv, is a named stderr line and nothing else.
if [ -f "$REPORT" ] && [ -r "$REPORT" ]; then
    awk -v rows="$ROWS" -v delta="$DELTA" '
        BEGIN { OFS="\t" }
        {
            line=$0
            sub(/ command=.*/,"",line); sub(/ detail=.*/,"",line)
            if(line !~ /^lane=/) next
            n=split(line,t,/[ \t]+/); delete v
            for(i=1;i<=n;i++) if(match(t[i],/^[a-z_]+=/)) v[substr(t[i],1,RLENGTH-1)]=substr(t[i],RLENGTH+1)
            fx=v["fixture"]; lane=v["lane"]
            if(fx=="" || lane=="") next
            if(v["machine"]=="" || v["region"]=="" || v["tv"]=="") { print "oracle-classify: unmapped report line for fixture=" fx > "/dev/stderr"; next }
            res=v["result"]; cls=v["class"]
            if(res=="") { print "oracle-classify: a report line names no result for fixture=" fx > "/dev/stderr"; next }
            print fx, v["machine"], v["region"], v["tv"], lane, cls, res, v["frame"], v["first"], v["reason"], v["video"] >> rows
            if(cls=="picture" && (res=="match" || res=="diff")) print "fixture/" fx, v["machine"], v["region"], v["tv"], lane, (res=="match"?"agree":"diverge"), v["frame"] >> delta
        }' "$REPORT"
else
    echo "oracle-classify: no readable report $REPORT" >&2
fi

# The candidate ledger comes from the one bounded parser. On a refusal the
# ledger is printed unchanged and the parser's own named line is forwarded.
if sh "$COMMON" oracle "$LEDGER" "$DELTA" >"$CANDIDATE" 2>"$ERR"; then
    cat "$ERR" >&2
else
    echo "oracle-classify: the ledger writer refused the delta" >&2
    cat "$ERR" >&2
    cat "$LEDGER" >"$CANDIDATE"
fi

# The issue body: the marker, the run identity, per-lane counts, five sections
# and the two standing notes. An absent or empty report prints nothing at all,
# so an empty body means exactly that the lane did not run.
issue_body() {
    [ -s "$REPORT" ] || return 0
    printf '%s\n' '<!-- oracle-lanes -->'
    awk -v url="${ORACLE_RUN_URL:-unknown}" -v sha="${ORACLE_SHA:-unknown}" -v event="${ORACLE_EVENT:-unknown}" '
        BEGIN { FS="\t" }
        {
            fx=$1; mach=$2; reg=$3; tv=$4; lane=$5; cls=$6; res=$7; frame=$8; first=$9; reason=$10; vid=$11
            k=fx SUBSEP mach SUBSEP reg SUBSEP tv
            if(!(k in seen)) { seen[k]=1; ord[++nk]=k; fxof[k]=fx; machof[k]=mach; regof[k]=reg; tvof[k]=tv; vidof[k]=vid }
            lr[k,lane]=res; lc[k,lane]=cls; lf[k,lane]=frame; ld[k,lane]=first; lx[k,lane]=reason
            if(!(lane in lseen)) { lseen[lane]=1; lorder[++nl]=lane }
            if(res=="match") mc[lane]++
            else if(res=="diff") dc[lane]++
            else if(res!="") sc[lane]++
        }
        function entry(k, which,   s,l) {
            l=which; sub(/,.*/,"",l)
            s="- lanes=" which " fixture=" fxof[k] " machine=" machof[k] (vidof[k]!=""?" video=" vidof[k]:"") " profile=" regof[k] "/" tvof[k]
            s=s " frame=" lf[k,l] " class=" lc[k,l]
            if(ld[k,l]!="") s=s " first=" ld[k,l]
            return s
        }
        function soft(k, lane) {
            return "- lane=" lane " fixture=" fxof[k] " machine=" machof[k] (vidof[k]!=""?" video=" vidof[k]:"") " profile=" regof[k] "/" tvof[k] " reason=" (lx[k,lane]==""?"none":lx[k,lane])
        }
        END {
            printf "Oracle lanes, %s run %s at commit %s.\n\n", event, url, sha
            print "Per-lane counts:"
            for(i=1;i<=nl;i++) { l=lorder[i]; printf "- %s: %d match, %d diff, %d not compared\n", l, mc[l]+0, dc[l]+0, sc[l]+0 }
            for(i=1;i<=nk;i++) {
                k=ord[i]
                mres=lr[k,"mame"]; gres=lr[k,"gpgx"]; fres=lr[k,"flubba"]
                mdiff=(mres=="diff"); gdiff=(gres=="diff")
                diag=(lc[k,"mame"]=="diagnostic" && mres=="diff") || (lc[k,"gpgx"]=="diagnostic" && gres=="diff") || (lc[k,"flubba"]=="diagnostic" && fres=="diff")
                if(diag) { dl=lc[k,"mame"]=="diagnostic"?"mame":(lc[k,"gpgx"]=="diagnostic"?"gpgx":"flubba"); na[++naa]=entry(k,dl) }
                else if(mdiff && lc[k,"mame"]=="picture") div[++nd]=entry(k,(gdiff?"mame,gpgx":"mame"))
                else if(gdiff && lc[k,"gpgx"]=="picture") cor[++nc]=entry(k,"gpgx")
                if(fres=="diff" && lc[k,"flubba"]=="picture") fb[++nf]=entry(k,"flubba")
                for(j=1;j<=nl;j++) { l=lorder[j]; r=lr[k,l]; if(r=="soft" || r=="error" || r=="loaded" || r=="refused") sf[++ns]=soft(k,l) }
            }
            if(!nd) print "\nNo divergence this run."
            print "\n## Divergences"
            if(nd) for(i=1;i<=nd;i++) print div[i]; else print "(none)"
            print "\n## Binary oracle (FluBBa)"
            if(nf) for(i=1;i<=nf;i++) print fb[i]; else print "(none)"
            print "\n## Corroboration (GPGX only, known left-half limitation)"
            if(nc) for(i=1;i<=nc;i++) print cor[i]; else print "(none)"
            print "\n## Not a picture claim"
            if(naa) for(i=1;i<=naa;i++) print na[i]; else print "(none)"
            print "\n## Not compared (soft)"
            if(ns) for(i=1;i<=ns;i++) print sf[i]; else print "(none)"
            print "\n## Standing notes"
            print "- The SMS half is a Mark III comparison: every MAME SMS machine loads a Sega BIOS this project may not fetch, so the owned SMS fixtures are compared against MAME'"'"'s sg1000m3 driver. The SMS2 picture is not compared."
            print "- Genesis Plus GX is corroboration only: it renders non-blank pictures in the left half only, so a GPGX-only difference is an oracle limitation and never a divergence."
        }' "$ROWS"
}

case $form in
--issue) issue_body ;;
--check) diff "$LEDGER" "$CANDIDATE" || true ;;
*) cat "$CANDIDATE" ;;
esac
exit 0
