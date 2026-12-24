#!/bin/sh
# Faults prevented: a 32-byte window of the owner's firmware dump inside a tree file, build output or release zip that could
# be committed or shipped, and a silent pass: only no dump configured says 0 compared and exits 0; a configured directory
# that is unusable or holds no dump, an unreadable target and a zip that will not open all fail, while an unreadable dump
# file is counted ignored. Prints ordinals, sizes and target names, the name last so a tab cannot truncate it. A dump
# window is compared when it holds more than 8 distinct values, or exactly 8 with no single byte's run of 24 or more
# filling it or ended within the last 8 bytes; a sparser window (7 or fewer values) and the padding-plus-digit shape are
# dropped. A false positive is loud, a false negative is a leak. The window set
# is written as 16-hex-digit hashes and
# sorted on disk, so RAM does not grow with the dump; a hash collision can only add a match, never drop one. Usage:
# firmware-window.sh [DUMPDIR [FILE...]]. Not covered: base64, decimal lists, XOR, compression, xxd and hexdump -C
# layouts, and a dump kept as a zip.
set -eu; export LC_ALL=C
cd "$(git rev-parse --show-toplevel)"
D=${1:-${COGMASTER_BIOS_DIR-}}; [ $# -gt 0 ] && shift
[ -z "$D" ] && [ -f .env.local ] && D=$(sed -n 's/^COGMASTER_BIOS_DIR=//p' .env.local)
[ -n "$D" ] || { echo 'firmware window: no dump configured, 0 compared'; exit 0; }
[ -d "$D" ] || { echo 'firmware window: the configured directory is not usable' >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/fwwin.XXXXXX"); trap 'rm -rf "$T"' EXIT
rd() { od -An -v -tx1 "$1" 2>/dev/null || echo "$2" >> "$T/u"; } # hex of $1; a failure is recorded under the name $2
targets() {
  if [ $# -gt 0 ]; then printf '%s\n' "$@"; return; fi
  git ls-files -z --cached --others --exclude-standard | tr '\0' '\n' | grep -Ev '^(bios|roms|private)/' || true
  printf '%s\n' build/*/libcogmaster.a build/*/cogmaster-run* build/*/libretro/cogmaster_libretro.*
  for z in build/*/cogmaster-*.zip; do
    [ -f "$z" ] && { mkdir -p "$T/$z" && unzip -qo "$z" -d "$T/$z" 2>/dev/null && find "$T/$z" -type f || echo "$z" >> "$T/u"; }
  done
}
: > "$T/dumps"; : > "$T/targets"
{
  for f in "$D"/*; do # a dump is a regular file of at most a 4 MiB image plus a 512-byte copier header (4,194,816 bytes)
    if [ -f "$f" ] && [ ! -L "$f" ]; then sz=$(wc -c "$f" 2>/dev/null | awk '{print $1}'); else sz=; fi
    if [ -n "$sz" ] && [ "$sz" -le 4194816 ]; then printf 'N %s\n' "$sz"; rd "$f" dump; else echo I; fi
  done
  targets "$@" | while IFS= read -r t; do
    [ -f "$t" ] || continue
    case $PWD/$t in "$D"/*) continue ;; esac
    printf 'T %s\n' "${t#"$T"/}"; rd "$t" "${t#"$T"/}"
    # a text target is also reduced to its byte literals: each even-length run of hex digits (0x41, $41, 4142), in order
    if grep -Iq . "$t"; then printf 'T %s\n' "${t#"$T"/}"; tr -cs '0-9a-fA-F' '\n' < "$t" | grep -E '^([0-9a-fA-F]{2})+$' | tr A-F a-f | fold -w 32; fi
  done
  echo Z
} | awk -v W="$T" '
  # a byte is a pair of lowercase hex digits; a window is 32 consecutive bytes (64 hex digits)
  function hb(s) { return index("0123456789abcdef", substr(s,1,1))*16 + index("0123456789abcdef", substr(s,2,1)) - 17 }
  BEGIN { P1=2147483647; P2=2147483629; A31=351420769; B31=537573107; dumps=W "/dumps"; tgts=W "/targets"; OFS="\t" }
  $1=="Z" { z=1; next }
  $1=="I" { ig++; next }
  $1=="N" { nd++; dsz[nd]=$2; d=1; n=0; win=""; h1=0; h2=0; u=0; delete c; pb=-1; run=0; big=0; age=0; next }
  $1=="T" { t=substr($0,3); d=0; n=0; win=""; h1=0; h2=0; pb=-1; run=0; big=0; age=0; next }
  # every other line holds hex bytes, rolled through a 32-byte window (u = distinct values in a dump window)
  { for (k=1; k<=NF; k++) for (j=1; j<=length($k); j+=2) { b=hb(substr($k,j,2))
      if (b==pb) run++; else { if (run>=24) { big=run; age=0 } run=1 } pb=b; age++
      if (n<32) { n++; win=win substr($k,j,2); h1=(h1*131+b)%P1; h2=(h2*137+b)%P2; if (d && c[b]++==0) u++ }
      else { b0=hb(substr(win,1,2)); win=substr(win,3) substr($k,j,2)
        if (d) { if (--c[b0]==0) u-- }
        h1=((h1-b0*A31)%P1+P1)%P1; h1=(h1*131+b)%P1
        h2=((h2-b0*B31)%P2+P2)%P2; h2=(h2*137+b)%P2
        if (d && c[b]++==0) u++ }
      if (n==32) { h=sprintf("%08x%08x",h1,h2); if (d) { if (u>=8 && !(u<=8 && (run>=24 || (big>=24 && age<=8)))) print h, nd, dsz[nd] >> dumps } else print h, t >> tgts } } }
  END { printf "%d %d %d\n", z+0, nd+0, ig+0 }' > "$T/status"
tab=$(printf '\t')
LC_ALL=C sort -u -S 32M -T "${TMPDIR:-/tmp}" "$T/dumps" -o "$T/dumps.s"
LC_ALL=C sort -u -S 32M -T "${TMPDIR:-/tmp}" "$T/targets" -o "$T/targets.s"
matches=0
if [ -s "$T/dumps.s" ] && [ -s "$T/targets.s" ]; then
  # join the two hash streams on the hash field, sort by name, then print the name last so a tab cannot truncate it
  LC_ALL=C join -t "$tab" "$T/dumps.s" "$T/targets.s" |
    LC_ALL=C sort -t "$tab" -k4 |
    awk -F "$tab" '{ n=$4; for (i=5; i<=NF; i++) n=n FS $i; if (!seen[n]++) printf "firmware window: dump %d (%d bytes) matches %s\n", $2, $3, n }' > "$T/matches"
  matches=$(wc -l < "$T/matches")
fi
z=0 nd=0 ig=0; read -r z nd ig < "$T/status" || true
rc=0
if [ "$z" -ne 1 ]; then echo 'firmware window: scan incomplete'; rc=2
elif [ "$matches" -eq 0 ] && [ "$nd" -eq 0 ]; then echo 'firmware window: no usable dump file in the directory'; rc=2
elif [ "$matches" -gt 0 ]; then cat "$T/matches"; rc=1
else printf 'firmware window: %d compared, %d ignored\n' "$nd" "$ig"; fi
# a target that could not be read or opened is named and never passes, but the scan has gone on to the later targets
if [ -s "$T/u" ]; then sed 's/^/firmware window: cannot read /' "$T/u" >&2; [ "$rc" -ne 0 ] || rc=2; fi
exit "$rc"
