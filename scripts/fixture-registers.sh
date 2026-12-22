#!/bin/sh
# Fault prevented: a fixture the build assembles but the digest or manifest register lacks, or the reverse.
set -u
d=$1 e=$2 m=$3 c=$4 t=$(mktemp -d) || exit 1
trap 'rm -rf "$t"' EXIT
for f in "$d"/*.sms "$d"/*.gg "$d"/*.sg "$d"/*.bin; do [ -e "$f" ] || continue; n=${f##*/}; n=${n%.*}; case $f in *.gg) [ -e "${f%.gg}.sms" ] && n=${n}_gg;; esac; echo "$n"; done | LC_ALL=C sort > "$t/b"
sed -n 's/^\([^#][^ ]*\) .*/\1/p' "$e" | LC_ALL=C sort > "$t/e"
sed -n 's/^# built: //p' "$m" | LC_ALL=C sort > "$t/m"
sed -n 's/^\([^,]*\),.*/\1/p' "$c" | grep -v -e '^rom$' -e '^bios_gg_nocart$' | LC_ALL=C sort -u > "$t/c"  # bios_gg_nocart names a diagnostic case over bios_gg, not a built image
diff -u "$t/e" "$t/b" >&2 || { echo "fixture-registers: tests/built/expected.txt and the built fixtures differ" >&2; exit 1; }
diff -u "$t/m" "$t/b" >&2 || { echo "fixture-registers: tests/roms/manifest.txt and the built fixtures differ" >&2; exit 1; }
! LC_ALL=C comm -23 "$t/c" "$t/e" | grep . >&2 || { echo "fixture-registers: tests/diag/expected.csv names a fixture tests/built/expected.txt lacks" >&2; exit 1; }
