#!/bin/sh
# Planning lives in a private repository, mounted here as the .planning submodule.
#
# Fault prevented: planning artifacts (the owner's library inventory, private paths,
# test results, notes about their own games) entering a public commit. The public
# repository tracks only the submodule pointer; `commit_docs` is false so GSD writes
# planning files without committing them; .githooks/pre-commit refuses a commit that
# stages a .planning/ path.
#
# Usage: scripts/planning.sh <init|status|commit|sync|pointer>
#
#   init     clone or update the private planning repository into .planning
#   status   show the pointer and any uncommitted planning changes
#   commit   commit planning changes in the private repository (message optional)
#   sync     commit (when there is anything to commit) and push the private repository
#   pointer  commit the updated submodule pointer in the public repository
#
# The pointer moves deliberately, at a phase boundary, not on every planning edit:
# a pointer bump is a public commit that names a private repository.
set -eu

root=$(git rev-parse --show-toplevel)
plan="$root/.planning"
url=$(git -C "$root" config -f .gitmodules --get submodule..planning.url 2>/dev/null || true)
url=${url:-https://github.com/szTheory/cogmaster-planning.git}

require_submodule() {
  [ -e "$plan/.git" ] || {
    echo "planning: .planning is not a submodule checkout; run scripts/planning.sh init" >&2
    exit 1
  }
}

case ${1:-status} in
  init)
    git -C "$root" submodule update --init --recursive .planning
    ;;
  status)
    require_submodule
    printf 'url: %s\n' "$url"
    printf 'pointer: %s\n' "$(git -C "$root" rev-parse :.planning 2>/dev/null || echo none)"
    printf 'checked out: %s\n' "$(git -C "$plan" rev-parse --short HEAD 2>/dev/null || echo none)"
    if [ -n "$(git -C "$plan" status --porcelain)" ]; then
      echo "uncommitted planning changes:"
      git -C "$plan" status --short
    else
      echo "uncommitted planning changes: none"
    fi
    ;;
  commit | sync)
    require_submodule
    if [ -n "$(git -C "$plan" status --porcelain)" ]; then
      git -C "$plan" add -A
      git -C "$plan" commit -m "${2:-planning: sync $(date -u +%Y-%m-%dT%H:%M:%SZ)}"
    else
      echo "planning: nothing to commit"
    fi
    if [ "${1:-}" = sync ]; then
      git -C "$plan" push origin HEAD
    fi
    ;;
  pointer)
    require_submodule
    git -C "$root" add .planning
    if git -C "$root" diff --cached --quiet -- .planning; then
      echo "planning: pointer already current"
    else
      git -C "$root" commit -m "${2:-chore(planning): move the planning pointer}" -- .planning
    fi
    ;;
  *)
    echo "usage: scripts/planning.sh <init|status|commit|sync|pointer>" >&2
    exit 2
    ;;
esac
