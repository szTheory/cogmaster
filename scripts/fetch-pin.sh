#!/bin/sh
# Download a pinned file by name and verify it before anything uses it.
#
#   scripts/fetch-pin.sh NAME DEST
#
# Fault prevented: an unpinned or tampered download reaching a build. NAME is a
# row of pins.txt ("name version url sha256"; $PINS names another file). The
# download lands in a temporary directory; only when its SHA-256 equals the
# row's is it unpacked into DEST (.tar.xz or .tar.gz, top directory stripped)
# or copied there. Prints DEST. Exit status 1 on any failure, 2 on misuse. A
# transient network error (curl exit 6, 7, 18, 28, 35, 52, 55 or 56) is retried
# up to the tries constant, so one dropped connection does not fail a hosted
# job; any other curl error, such as an HTTP error status, fails on the first
# call. Each call is bounded: connect 20 s, no progress for 30 s, 120 s wall,
# so a stalled download fails inside the job instead of holding a configure or
# a lane open.
set -eu
set -f

# One bound block per script, never a duplicated literal: the connect, stall and
# wall limits in seconds and the retry count. FETCH_PIN_* overrides are for tests.
connect=${FETCH_PIN_CONNECT:-20}
wall=${FETCH_PIN_WALL:-120}
stall=${FETCH_PIN_STALL:-30}
tries=${FETCH_PIN_TRIES:-3}

if [ $# -ne 2 ]; then
  echo "usage: fetch-pin.sh NAME DEST" >&2
  exit 2
fi
name=$1
dest=$2
pins=${PINS:-$(dirname "$0")/../pins.txt}

row=$(awk -v n="$name" '$1 == n { print; exit }' "$pins")
if [ -z "$row" ]; then
  echo "fetch-pin: no row $name in $pins" >&2
  exit 1
fi
# shellcheck disable=SC2086 # split the row into its four fields
set -- $row
url=$3
want=$4

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
file=$tmp/${url##*/}
# curl's own --retry skips DNS, connect and TLS errors, so those exit codes are retried here.
try=1
while :; do
  rc=0
  curl -fsSL --connect-timeout "$connect" --max-time "$wall" --speed-limit 1 --speed-time "$stall" -o "$file" "$url" || rc=$?
  [ "$rc" -ne 0 ] || break
  again=
  case $rc in 6|7|18|28|35|52|55|56) [ "$try" -ge "$tries" ] || again=1 ;; esac
  [ -n "$again" ] || { echo "fetch-pin: $name: download failed (curl $rc)" >&2; exit 1; }
  try=$((try + 1))
  sleep "${FETCH_PIN_RETRY_DELAY:-2}"
done
if command -v sha256sum >/dev/null 2>&1; then
  got=$(sha256sum "$file")
else
  got=$(shasum -a 256 "$file")
fi
got=${got%% *}
if [ "$got" != "$want" ]; then
  echo "fetch-pin: $name: sha256 mismatch: pins.txt has $want, the download is $got" >&2
  exit 1
fi

mkdir -p "$dest"
case $file in
  *.tar.xz | *.tar.gz) tar -xf "$file" -C "$dest" --strip-components=1 ;;
  *) cp "$file" "$dest/" ;;
esac
echo "$dest"
