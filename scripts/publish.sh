#!/bin/sh
# Publish steps shared by the release and its rehearsal, each safe to re-run:
#   publish.sh prepare DIR                 exactly the 18 zips, one commit; SHA256SUMS
#   publish.sh upload TAG RELEASE_ID DIR   upload to that release, replacing; three tries an asset,
#                                          UPLOAD_RETRY_DELAY seconds apart (default 10)
#   publish.sh notes TAG RELEASE_ID        append the behaviour revision and who loads older states
#                                          to that draft's body, once
#   publish.sh attested DIR                attestations verify; tampered copies do not
#   publish.sh verify TAG DIR              attested, then the published release
#   publish.sh rehearsal-create TAG        a draft prerelease at EXPECTED_SHA; prints its ID
#   publish.sh rehearsal-delete TAG [ID]   delete a rehearsal release and its tag
# Fault prevented: a release with a missing, extra, unverifiable or tampered
# asset, or with archives built from another commit, or with a stale version,
# or a release that accepts a pull request's attestation. prepare reads
# EXPECTED_SHA and, when TAG names a release, asserts version.txt, the manifest
# and ${TAG#v} agree before any upload; the rest call gh with GH_TOKEN and
# GITHUB_REPOSITORY, and attested and verify accept only attestations made on
# SOURCE_REF, which for a release is refs/heads/main. verify asserts published,
# immutable and the tag's sha equal to EXPECTED_SHA, and reads EXPECT_PRERELEASE
# (default true) so a re-run after promotion passes. It also requires the
# downloads to be signed by release.yml; only a rehearsal-* tag may name another
# workflow file in SIGNER_WORKFLOW (ci.yml, where the rehearsal runs), so a
# release never accepts a rehearsal's signer. notes compares this tree's public
# header with the previous published v release's and fails, changing nothing,
# where either cannot be read: hosts act on those lines, so none is a default.
set -eu

fail() {
  echo "publish: $*" >&2
  exit 1
}

names() {
  for c in library runner libretro; do
    for o in linux macos windows; do
      for a in x64 arm64; do echo "cogmaster-$c-$o-$a.zip"; done
    done
  done | LC_ALL=C sort
}

sha256() {
  if command -v sha256sum > /dev/null 2>&1; then sha256sum -- "$@"; else shasum -a 256 -- "$@"; fi
}

# DIR holds the zips at its top and each build leg's commit.txt below it.
prepare() {
  [ -n "${EXPECTED_SHA:-}" ] || fail "EXPECTED_SHA is not set"
  # A release publishes assets built from one commit under the version its tag names;
  # a stale version.txt or manifest would publish the wrong version irreversibly. A
  # rehearsal tag and the tests that call prepare without a tag skip the assertion.
  case ${TAG:-} in
    '' | rehearsal-*) : ;;
    *)
      root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
      want=${TAG#v}
      got=$(cat "$root/version.txt")
      [ "$got" = "$want" ] || fail "version.txt is $got, not $want"
      got=$(jq -r '."."' "$root/.release-please-manifest.json") || fail "cannot read the release manifest"
      [ "$got" = "$want" ] || fail "the manifest is $got, not $want"
      ;;
  esac
  bad=0
  for n in $(names); do
    [ -f "$1/$n" ] || { echo "publish: missing $n" >&2; bad=1; }
  done
  for f in "$1"/* "$1"/.[!.]*; do
    n=${f##*/}
    if [ -f "$f" ] && [ "$n" != SHA256SUMS ] && ! names | grep -Fqx -- "$n"; then
      echo "publish: unexpected $n" >&2
      bad=1
    fi
  done
  [ "$bad" -eq 0 ] || fail "$1 does not hold exactly the 18 archives"
  commits=$(find "$1" -name commit.txt)
  count=$(printf '%s\n' "$commits" | grep -c . || true)
  [ "$count" -eq 6 ] || fail "$count commit.txt files, expected 6, one per build leg"
  printf '%s\n' "$commits" | while IFS= read -r f; do
    got=$(tr -d '\r\n' < "$f")
    [ "$got" = "$EXPECTED_SHA" ] || fail "$f records $got, not $EXPECTED_SHA"
  done
  (cd "$1" && sha256 $(names)) > "$1/SHA256SUMS"
  echo "publish: 18 archives from $EXPECTED_SHA; SHA256SUMS written"
}

# One try at one asset: RELEASE_ID NAME FILE. A failed POST can leave a half-made asset whose
# name GitHub then refuses, so each try lists again and deletes that name first. Each step
# returns on failure itself, because set -e is off in a function used as a condition.
upload_once() {
  ids=$(gh api "repos/$REPO/releases/$1/assets?per_page=100" --jq ".[] | select(.name == \"$2\") | .id") || return 1
  for id in $ids; do
    gh api -X DELETE "repos/$REPO/releases/assets/$id" > /dev/null || return 1
  done
  gh api -X POST "https://uploads.github.com/repos/$REPO/releases/$1/assets?name=$2" \
    -H 'Content-Type: application/octet-stream' --input "$3" > /dev/null
}

# By release ID, because a draft cannot be looked up by its tag; an asset already there is
# replaced. It ends by reading the release back, so publishing never follows an incomplete set.
upload() {
  found=$(gh api "repos/$REPO/releases/$2" --jq .tag_name)
  [ "$found" = "$1" ] || fail "release $2 is $found, not $1"
  for n in $(names) SHA256SUMS; do
    try=1
    until upload_once "$2" "$n" "$3/$n"; do
      [ "$try" -lt 3 ] || fail "cannot upload $n"
      try=$((try + 1))
      sleep "${UPLOAD_RETRY_DELAY:-10}"
    done
    echo "publish: uploaded $n"
  done
  held=$(gh api "repos/$REPO/releases/$2/assets?per_page=100" --jq '.[] | "\(.state) \(.size) \(.name)"')
  want=$({ names; echo SHA256SUMS; } | LC_ALL=C sort)
  got=$(printf '%s\n' "$held" | awk '$1 == "uploaded" && $2 > 0 { print $3 }' | LC_ALL=C sort)
  [ "$(printf '%s\n' "$held" | grep -c .)" -eq 19 ] && [ "$got" = "$want" ] ||
    fail "release $2 does not hold exactly the 18 archives and SHA256SUMS, each uploaded and non-empty"
}

# Run before publishing too, because a published release cannot be changed.
attested() {
  tmp=${RUNNER_TEMP:-${TMPDIR:-/tmp}}/publish-verify
  rm -rf "$tmp"
  mkdir -p "$tmp/download"
  for n in $(names); do
    gh attestation verify "$1/$n" --repo "$REPO" --source-ref "$SOURCE_REF" > /dev/null ||
      fail "$n: its attestation does not verify from $SOURCE_REF"
    cp "$1/$n" "$tmp/$n"
    size=$(wc -c < "$tmp/$n")
    last=$(tail -c 1 "$tmp/$n" | od -An -tu1 | tr -d ' ')
    printf "$(printf '\\%03o' $((last ^ 255)))" | dd of="$tmp/$n" bs=1 seek=$((size - 1)) conv=notrunc 2> /dev/null
    if cmp -s "$1/$n" "$tmp/$n"; then fail "$n: the copy was not changed"; fi
    if gh attestation verify "$tmp/$n" --repo "$REPO" > /dev/null 2>&1; then
      fail "$n: a copy with its last byte flipped verifies"
    fi
    echo "publish: $n verifies; a copy with its last byte flipped fails, as expected"
  done
}

# Only an attestation made on main by release.yml is release provenance: a
# pull request's rehearsal signs from its own ref, with ci.yml.
verify() {
  case $1 in
    rehearsal-*) signer=${SIGNER_WORKFLOW:-release.yml} ;;
    *)
      signer=release.yml
      [ "$SOURCE_REF" = refs/heads/main ] || fail "$1 verifies only from refs/heads/main, not $SOURCE_REF"
      ;;
  esac
  attested "$2"
  draft=$(gh release view "$1" --repo "$REPO" --json isDraft --jq .isDraft)
  [ "$draft" = false ] || fail "$1 is not published"
  immutable=$(gh release view "$1" --repo "$REPO" --json isImmutable --jq .isImmutable)
  [ "$immutable" = true ] || fail "$1 is not immutable"
  [ "$(gh api "repos/$REPO/commits/$1" --jq .sha)" = "$EXPECTED_SHA" ] || fail "$1 is not at $EXPECTED_SHA"
  # A release publishes as a prerelease, verifies, then promotes; a re-run after
  # promotion sees isPrerelease=false and must not fail on it.
  prerelease=$(gh release view "$1" --repo "$REPO" --json isPrerelease --jq .isPrerelease)
  if [ "${EXPECT_PRERELEASE:-true}" = false ]; then
    [ "$prerelease" = false ] || fail "$1 is still a prerelease"
  else
    [ "$prerelease" = true ] || fail "$1 is not a prerelease"
  fi
  gh release verify "$1" --repo "$REPO"
  want=$({ names; echo SHA256SUMS; } | LC_ALL=C sort)
  i=0
  until [ "$(gh release view "$1" --repo "$REPO" --json assets \
    --jq '.assets[] | select(.size > 0) | .name' | LC_ALL=C sort)" = "$want" ]; do
    i=$((i + 1))
    [ "$i" -lt 6 ] || fail "$1 does not list the 18 archives and SHA256SUMS, all non-empty"
    sleep 10
  done
  # The tag's own URL, never the latest alias: a re-run for an older release
  # must check that release. install-line-latest tests the alias.
  base=https://github.com/$REPO/releases/download/$1/
  for n in $(names) SHA256SUMS; do
    curl -fsSL --retry 3 -o "$tmp/download/$n" "$base$n" || fail "cannot download $base$n"
  done
  cmp -s "$2/SHA256SUMS" "$tmp/download/SHA256SUMS" || fail "the published SHA256SUMS differs"
  (cd "$tmp/download" && sha256 $(names)) | cmp -s - "$2/SHA256SUMS" || fail "a downloaded zip differs"
  for n in $(names); do
    gh attestation verify "$tmp/download/$n" --repo "$REPO" \
      --signer-workflow "$REPO/.github/workflows/$signer" --source-ref "$SOURCE_REF" > /dev/null ||
      fail "downloaded $n does not verify as $signer from $SOURCE_REF"
  done
  echo "publish: $1 published with 19 assets; every download matches SHA256SUMS and verifies"
}

# $1 a public header, $2 a macro: its number, or nothing where the header does not define it.
# A definition that is not one plain number fails.
constant() {
  value=$(sed -n "s/^#define $2[[:space:]]//p" "$1" | tr -d ' \t\r')
  case $value in *[!0-9]*) return 1 ;; esac
  echo "$value"
}

# The same, for a macro the header must define.
number() {
  n=$(constant "$1" "$2") && [ -n "$n" ] || fail "$1 holds no number for $2"
  echo "$n"
}

by_version() { LC_ALL=C sort -t. -k1,1n -k2,2n -k3,3n; }

# TAG RELEASE_ID. The previous release is the highest published v release below TAG, or the
# highest of all for a rehearsal tag. A body that already holds the block is left as it is.
notes() {
  found=$(gh api "repos/$REPO/releases/$2" --jq .tag_name)
  [ "$found" = "$1" ] || fail "release $2 is $found, not $1"
  body=$(gh api "repos/$REPO/releases/$2" --jq '.body // ""')
  case $body in *'<!-- states:begin -->'*) echo "publish: release $2 already holds its state notes"; return ;; esac
  header=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)/include/cogmaster.h
  format=$(number "$header" COGMASTER_STATE_FORMAT_VERSION)
  revision=$(number "$header" COGMASTER_BEHAVIOUR_REVISION)
  floor=$(number "$header" COGMASTER_STATE_OLDEST_BEHAVIOUR)

  tags=$(gh api --paginate "repos/$REPO/releases?per_page=100" \
    --jq '.[] | select((.draft or .prerelease) | not) | .tag_name')
  versions=$(printf '%s\n' "$tags" | tr -d '\r' | sed -n 's/^v\([0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\)$/\1/p')
  case $1 in
    rehearsal-*) previous=$(printf '%s\n' "$versions" | by_version | tail -n 1) ;;
    *) previous=$(printf '%s\n' "$versions" "${1#v}" | by_version |
         awk -v tag="${1#v}" '$0 == tag { print last; exit } { last = $0 }') ;;
  esac
  [ -n "$previous" ] || fail "no published release before $1"
  tmp=${RUNNER_TEMP:-${TMPDIR:-/tmp}}/publish-notes
  rm -rf "$tmp"
  mkdir -p "$tmp"
  gh api -H 'Accept: application/vnd.github.raw+json' \
    "repos/$REPO/contents/include/cogmaster.h?ref=v$previous" > "$tmp/previous.h"
  old_format=$(number "$tmp/previous.h" COGMASTER_STATE_FORMAT_VERSION)
  old_revision=$(number "$tmp/previous.h" COGMASTER_BEHAVIOUR_REVISION)
  old_floor=$(constant "$tmp/previous.h" COGMASTER_STATE_OLDEST_BEHAVIOUR) ||
    fail "v$previous: the floor is not a number"
  # A release from before the floor existed does not count as a raised floor.
  old_floor=${old_floor:-$floor}

  behaviour="Behaviour revision: unchanged ($revision)"
  [ "$revision" = "$old_revision" ] || behaviour="Behaviour revision: changed ($old_revision -> $revision)"
  caveat='A cartridge whose board or RAM size changed may still be refused.'
  if [ "$format" != "$old_format" ]; then
    states="no (state format $old_format -> $format)" caveat=
  elif [ "$floor" -gt "$old_revision" ]; then
    states="no (behaviour floor raised to $floor)" caveat=
  elif [ "$revision" = "$old_revision" ] && [ "$floor" = "$old_floor" ]; then
    states="yes, in every host"
  else
    states="yes, from behaviour revision $floor, in the RetroArch core and hosts that use the older-state load"
  fi
  block=$(printf '%s\n' '<!-- states:begin -->' "$behaviour" "Older states load: $states" \
    ${caveat:+"$caveat"} '<!-- states:end -->')
  if [ -n "$body" ]; then
    printf '%s\n\n%s\n' "$body" "$block"
  else
    printf '%s\n' "$block"
  fi > "$tmp/body.md"
  # GitHub untags a draft on an edit that does not send its tag, and publishing would then make
  # "untagged-..." the release's tag for good.
  kept=$(gh api -X PATCH "repos/$REPO/releases/$2" -f tag_name="$1" -F "body=@$tmp/body.md" --jq .tag_name)
  [ "$kept" = "$1" ] || fail "release $2 is $kept after writing its notes, not $1"
  printf '%s\n' "$block"
}

# Every page, so a release past the first 100 is still found; a draft has no
# tag to look up by.
release_id() {
  gh api --paginate "repos/$REPO/releases?per_page=100" --jq ".[] | select(.tag_name == \"$1\") | .id"
}

# The ID comes from the create response: a new draft can be missing from the
# release list for a while.
rehearsal_create() {
  [ -n "${EXPECTED_SHA:-}" ] || fail "EXPECTED_SHA is not set"
  id=$(release_id "$1")
  if [ -z "$id" ]; then
    id=$(gh api -X POST "repos/$REPO/releases" -f tag_name="$1" -f target_commitish="$EXPECTED_SHA" \
      -f name="$1" -f body="Rehearsal; deleted at the end of this run." -F draft=true -F prerelease=true \
      -f make_latest=false --jq .id)
  fi
  [ -n "$id" ] || fail "no release $1 after creating it"
  echo "$id"
}

# A delete can read back as still there for a short while: read up to six times, five seconds
# apart, and report whether the last read still found it.
gone() {
  gone_i=0
  while :; do
    "$@" || return 0
    gone_i=$((gone_i + 1))
    [ "$gone_i" -lt 6 ] || return 1
    sleep 5
  done
}
has_release() { [ -n "$(release_id "$1")" ]; }

# The release goes before its tag, which an immutable release protects. A failure re-issues the
# delete once, without hiding its error, so the log names why the object is still there.
rehearsal_delete() {
  if [ -n "${2:-}" ]; then
    gh api -X DELETE "repos/$REPO/releases/$2" > /dev/null 2>&1 || true
    gone gh api "repos/$REPO/releases/$2" > /dev/null 2>&1 ||
      { gh api -X DELETE "repos/$REPO/releases/$2" || true; fail "release $2 still exists"; }
  fi
  gh release delete "$1" --repo "$REPO" --yes > /dev/null 2>&1 || true
  gone has_release "$1" ||
    { gh release delete "$1" --repo "$REPO" --yes || true; fail "$1 still has a release"; }
  gh api -X DELETE "repos/$REPO/git/refs/tags/$1" > /dev/null 2>&1 || true
  gone gh api "repos/$REPO/git/ref/tags/$1" > /dev/null 2>&1 ||
    { gh api -X DELETE "repos/$REPO/git/refs/tags/$1" || true; fail "tag $1 still exists"; }
  echo "publish: $1 and its release are gone"
}

cmd=${1:-}
[ $# -eq 0 ] || shift
case $cmd in rehearsal-*) case ${1:-} in rehearsal-*) ;; *) fail "$cmd: '${1:-}' is not a rehearsal tag" ;; esac ;; esac
case $cmd in upload | notes | attested | verify | rehearsal-*) REPO=${GITHUB_REPOSITORY:?publish: GITHUB_REPOSITORY is not set} ;; esac
case $cmd in attested | verify) SOURCE_REF=${SOURCE_REF:?publish: SOURCE_REF is not set} ;; esac
case "$cmd $#" in
  "prepare 1") prepare "$1" ;;
  "upload 3") upload "$1" "$2" "$3" ;;
  "notes 2") notes "$1" "$2" ;;
  "attested 1") attested "$1" ;;
  "verify 2") verify "$1" "$2" ;;
  "rehearsal-create 1") rehearsal_create "$1" ;;
  "rehearsal-delete 1" | "rehearsal-delete 2") rehearsal_delete "$1" "${2:-}" ;;
  *) fail "usage: publish.sh prepare DIR | upload TAG RELEASE_ID DIR | notes TAG RELEASE_ID | attested DIR | verify TAG DIR | rehearsal-create TAG | rehearsal-delete TAG [RELEASE_ID]" ;;
esac
