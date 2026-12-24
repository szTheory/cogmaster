#!/bin/sh
# Fault prevented: a candidate replaces the judge or silently rewrites passing compatibility facts.
set -eu
# Fault prevented: a base judge that reads only the old machine vocabulary, so a ledger naming a term it has never heard of fails by
# construction. Answer 0 only for the exact pair: the head grammar is the base grammar plus the terms the head ledger uses. An
# unreadable grammar, a term the head grammar rejects, a dropped base term or no new term answers 1, and the caller runs the base
# judge, which fails closed. The head tests have already parsed the head ledger before this is asked.
if [ "${1-}" = vocabulary ]; then
  [ "$#" -eq 3 ] && [ -f "$2" ] && [ -f "$3" ] || exit 1
  here=$(dirname "$0")
  base=$(sed -n 's/.*f\[3\] !~ \/\^(\([a-z0-9_|-]*\))\$\/.*/\1/p' "$2" | head -n 1)
  head=$(sed -n 's/.*f\[3\] !~ \/\^(\([a-z0-9_|-]*\))\$\/.*/\1/p' "$here/compat-common.sh" | head -n 1)
  used=$(sh "$here/compat-common.sh" cases "$3" 2>/dev/null | sed -n 's/^set(compat_[0-9]*_machine \[\[\(.*\)\]\])$/\1/p' | sort -u | tr '\n' ' ')
  [ -n "$base" ] && [ -n "$head" ] && [ -n "$used" ] || exit 1
  if awk -v base="$base" -v head="$head" -v used="$used" 'BEGIN {
      nb=split(base,b,"|"); nh=split(head,h,"|"); nu=split(used,u," ")
      for(i=1;i<=nb;i++) B[b[i]]=1
      for(i=1;i<=nh;i++) H[h[i]]=1
      for(i=1;i<=nu;i++) { if(!(u[i] in H)) exit 1; U[u[i]]=1 }
      added=0; for(m in U) if(!(m in B)) added++
      if(!added) exit 1
      for(m in H) if(!(m in B) && !(m in U)) exit 1
      for(m in B) if(!(m in H)) exit 1
      exit 0
    }'; then exit 0; fi
  exit 1
fi
[ "$#" -ge 6 ] && [ "$#" -le 7 ] && [ -f "$3" ] && [ "$(wc -c < "$3")" -le 4194304 ] || exit 2
COMPAT_ALLOW=$3 COMPAT_TODAY=$4 COMPAT_BASE_REV=$5 COMPAT_HEAD_REV=$6
export COMPAT_ALLOW COMPAT_TODAY COMPAT_BASE_REV COMPAT_HEAD_REV
if [ "$#" = 7 ]; then set -- "$1" "$2" "$7"; else set -- "$1" "$2"; fi
exec sh "$(dirname "$0")/compat-common.sh" ratchet "$@"
