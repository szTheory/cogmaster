#!/bin/sh
# Checks that the repository is a clean copy of main before a milestone-close pull request.
#   sh scripts/milestone-close.sh     from a checkout of main, with gh signed in
# It prints one row per check, "name  ok|off|unknown  reason", then one summary line: open-prs (any open pull
# request), main-ci (CI required on the head of main), release (latest release against the manifest, no draft
# outside a rehearsal, the release workflow's own CI required on its tag), release-pr (a merged release pull
# request still pending), tree (on main, clean, at the remote head) and unreleased (feat, fix or perf commits
# since the latest tag). The reasons hold counts and 7-character shas only. Exit status: 0 when every row is ok,
# 1 when any row is off, 2 when no row is off but one could not be read (a failed gh call, a rate limit, a CI run
# still in progress).
# A final report-only share line names added lines by path set over the latest release tag (or BASE): source
# (src include runner host libretro), verification (tests) and docs (docs, README.md, AGENTS.md, PROVENANCE.md,
# ASSET_POLICY.md), with verification divided by source. Added lines under cmake/, scripts/ and tools/ fall in
# no bucket, so the printed sets do not sum to the diff. It is excluded from the 0/1/2 contract: an unreadable
# range prints unknown range and never changes the exit status, with no threshold, quota or ceiling. No fourth
# bucket is added for those paths because the row is report-only and rule 7 keeps a report-only line report-only.
# Fault prevented: a milestone closed while a pull request is open, CI or a release is red or stuck, a
# releasable commit is unreleased, or the work tree is not a clean copy of main. The release row reads the
# release workflow's own check run, `release-ci / CI required`, so a same-commit push run's failure is not
# read as the release's, and a rehearsal-* draft in flight is not read as a stuck release. It only reads: no
# write request, no retry. Every gh answer is taken as v=$(gh ...) || v=unknown and never goes through a pipe,
# so a failed call is an unknown row and cannot be a green one.
set -eu
LC_ALL=C
export LC_ALL

n_off=0
n_unknown=0
row() {
  case $2 in off) n_off=$((n_off + 1)) ;; unknown) n_unknown=$((n_unknown + 1)) ;; esac
  printf '%-11s  %s  %s\n' "$1" "$2" "$3"
}
short() { printf '%s' "$1" | cut -c1-7; }
# The word of a CI required check run: success is ok, a failed end is off, anything else is not yet known.
verdict() {
  case $1 in success) echo ok ;; failure | cancelled | timed_out) echo off ;; *) echo unknown ;; esac
}
# A count row: 0 is ok, a positive number is off, anything else is unknown.
count() {
  case $2 in
    0) row "$1" ok "$3" ;;
    '' | *[!0-9]*) row "$1" unknown "not readable" ;;
    *) row "$1" off "$2 $4" ;;
  esac
}
# The report-only share line: added lines by path set over the latest release tag
# (or BASE) to HEAD, with verification divided by source. It prints directly and
# never calls the status helper, so it cannot change the exit status.
share() {
  base=${BASE:-$latest}
  if [ "$base" = unknown ] || ! git rev-parse --verify -q "$base^{commit}" >/dev/null; then
    printf '%-11s  %s  %s\n' share report "unknown range $base"
    return
  fi
  src=$(git log --numstat --no-merges --format= "$base..HEAD" -- src include runner host libretro | awk '{ a += $1 } END { print a + 0 }')
  ver=$(git log --numstat --no-merges --format= "$base..HEAD" -- tests | awk '{ a += $1 } END { print a + 0 }')
  doc=$(git log --numstat --no-merges --format= "$base..HEAD" -- docs README.md AGENTS.md PROVENANCE.md ASSET_POLICY.md | awk '{ a += $1 } END { print a + 0 }')
  ratio=$(awk -v v="$ver" -v s="$src" 'BEGIN { if (s > 0) printf "%.2fx", v / s; else print "n/a" }')
  printf '%-11s  %s  %s\n' share report "source $src, verification $ver, docs $doc, $ratio"
}

repo=$(gh repo view --json nameWithOwner --jq .nameWithOwner) || repo=unknown
main=$(gh api "repos/$repo/commits/main" --jq .sha) || main=unknown
branch=$(git symbolic-ref --short -q HEAD) || branch=detached
dirty=$(git status --porcelain)
head=$(git rev-parse HEAD)

n=$(gh api "repos/$repo/pulls?state=open&per_page=100" --jq length) || n=unknown
count open-prs "$n" "0 open" "open"

if [ "$main" = unknown ]; then
  row main-ci unknown "remote main unknown"
else
  w=$(gh api "repos/$repo/commits/$main/check-runs?check_name=CI%20required" --jq '[.check_runs[] | .conclusion // .status] | first // "unknown"') || w=unknown
  row main-ci "$(verdict "$w")" "CI required $w at $(short "$main")"
fi

# Fault prevented: a Windows shell rewriting origin/main:path into a ;-separated path list, which left the manifest unread.
m=$(MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*' git show origin/main:.release-please-manifest.json) || m=unknown
ver=
[ "$m" = unknown ] || ver=$(printf '%s\n' "$m" | sed -n 's/.*"\.":[[:space:]]*"\([^"]*\)".*/\1/p')
want=unknown
[ -z "$ver" ] || want=v$ver
latest=$(gh api "repos/$repo/releases/latest" --jq .tag_name) || latest=unknown
drafts=$(gh api --paginate "repos/$repo/releases" --jq '.[] | select(.draft) | select(.tag_name | startswith("rehearsal-") | not) | .id') || drafts=unknown
tagci=unknown
[ "$latest" = unknown ] || tagci=$(gh api "repos/$repo/commits/$latest/check-runs?per_page=100" --jq '[.check_runs[] | select(.name == "release-ci / CI required") | .conclusion // .status] | first // "missing"') || tagci=unknown
if [ "$latest" != unknown ] && [ "$want" != unknown ] && [ "$latest" != "$want" ]; then
  row release off "latest $latest, manifest $want"
elif [ "$drafts" != unknown ] && [ -n "$drafts" ]; then
  row release off "a draft release exists"
elif [ "$(verdict "$tagci")" = off ]; then
  row release off "CI required $tagci on $latest"
elif [ "$latest" = unknown ] || [ "$want" = unknown ] || [ "$drafts" = unknown ] || [ "$(verdict "$tagci")" != ok ]; then
  row release unknown "latest $latest, manifest $want, drafts ${drafts:-none}, tag CI $tagci"
else
  row release ok "$latest, no draft, CI success"
fi

p=$(gh api "search/issues?q=repo:$repo+is:pr+is:merged+label:%22autorelease:%20pending%22" --jq .total_count) || p=unknown
count release-pr "$p" "none pending" "merged still pending: the tag step failed"

if [ "$branch" != main ]; then
  row tree off "branch $branch"
elif [ -n "$dirty" ]; then
  row tree off "$(printf '%s\n' "$dirty" | grep -c .) changed or untracked"
elif [ "$main" = unknown ]; then
  row tree unknown "remote main unknown"
elif [ "$head" != "$main" ]; then
  row tree off "head $(short "$head") behind or ahead of main $(short "$main")"
else
  row tree ok "main at $(short "$main")"
fi

u=unknown
[ "$latest" = unknown ] || u=$(gh api "repos/$repo/compare/$latest...main" --jq '[.commits[].commit.message | split("\n")[0] | select(test("^(feat|fix|perf)[(!:]"))] | length') || u=unknown
count unreleased "$u" "none since $latest" "releasable commits since $latest"

share

if [ $((n_off + n_unknown)) -eq 0 ]; then
  echo 'close-check: all ok'
  exit 0
fi
echo "close-check: $n_off off, $n_unknown unknown"
if [ "$n_off" -gt 0 ]; then
  exit 1
fi
exit 2
