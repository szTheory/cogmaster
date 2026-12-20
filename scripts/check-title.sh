#!/bin/sh
# Fault prevented: an invalid squash title, wrong release type or CI skip in the title/body.
set -u
export LC_ALL=C
title=${1-}
body=$(cat) # all of it first, so the writer never meets a closed pipe
status=0
fail() {
  echo "check-title: $1" >&2
  status=1
}
case $title in *'
'*) fail "the title is more than one line" ;; esac
printf '%s\n' "$title" |
  grep -Eq '^(feat|fix|perf|docs|test|build|ci|chore|refactor|style|revert)(\([a-z][a-z0-9._-]*\))?!?: [a-z]' ||
  fail "not a Conventional Commit title, e.g. 'fix(runner): exit 2 on a missing file': $title"
printf '%s\n' "$title" | grep -Eq '^(feat|fix|perf)\((ci|release|build|test|docs)\)' &&
  fail "pipeline work cuts no release: use ci:, build:, test: or docs: instead of $title"
skip='\[(skip ci|ci skip|no ci|skip actions|actions skip)\]|skip-checks: ?true'
printf '%s\n' "$title" | grep -Eiq "$skip" && fail "the title holds a CI skip token"
printf '%s\n' "$body" | grep -Eiq "$skip" && fail "the body holds a CI skip token"
paths=${2-}
if [ -n "$paths" ] && [ -r "$paths" ] && { grep -Eq '^(src|include|runner|host|libretro|cmake)/' "$paths" || grep -Fxq '(listing failed)' "$paths"; }; then
  printf '%s\n' "$title" | grep -Eq '^(feat|fix|perf)(\([a-z][a-z0-9._-]*\))?!?: ' || fail "a source change needs a feat, fix or perf title: $title"
fi
exit "$status"
