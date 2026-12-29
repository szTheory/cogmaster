# Owned fixtures and registrations for the download retries, the library dirty-tree refusal and the milestone-close
# check; no policy logic lives here. Included by the ci lane from tests/policy/tests.cmake, so every build leg and the
# wasm32 run register these controls and none downloads anything real: a refused local port, missing or tampered file://
# URLs, a fake curl, a fake gh and throwaway repositories. Every byte a shell reads is written with
# file(CONFIGURE ... NEWLINE_STYLE UNIX) or by the shell, never file(WRITE), which writes CRLF on Windows. Scripts
# handed to a shell through -c hold no semicolon, which the command list would split.
find_program(tooling_sh sh REQUIRED)
find_program(tooling_jq jq REQUIRED)
set(tooling ${PROJECT_BINARY_DIR}/policy/tooling)
file(REMOVE_RECURSE ${tooling})
file(MAKE_DIRECTORY ${tooling})
set(tooling_expect ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake)
set(tooling_mail fixture@users.noreply.github.com)
set(tooling_id GIT_AUTHOR_NAME=fixture GIT_AUTHOR_EMAIL=${tooling_mail} GIT_COMMITTER_NAME=fixture GIT_COMMITTER_EMAIL=${tooling_mail})

# Fault prevented: a download path that holds a configure open on a stalled transfer, retries an error that cannot
# pass, or accepts a tarball whose digest differs. One fake curl asserts that the bounded flags are present, counts its
# calls beside itself, and simulates a transient code (6 on the first two calls, then the payload), an HTTP error (22,
# exits at once) and a wrong payload (a digest mismatch, refused once). The WLA-DX script and fetch-pin.sh share the
# same downloader, so both drivers are exercised: the WLA-DX one through script-mode delegation. The throwaway pins row
# is read by the shell, never file(WRITE).
# Timeout: 30 s; 2 x 1.98 s, slowest of 7 runs, run 48475404538.
set(tooling_payload "tool payload\n")
string(SHA256 tooling_digest "${tooling_payload}")
set(tooling_curl_head [=[
#!/bin/sh
d=$(dirname "$0")
c=; w=; l=; s=
while [ $# -gt 0 ]
do
  case $1 in
    --connect-timeout) c=$2 ; shift ;;
    --max-time) w=$2 ; shift ;;
    --speed-limit) l=$2 ; shift ;;
    --speed-time) s=$2 ; shift ;;
    -o) out=$2 ; shift ;;
  esac
  shift
done
[ "$c" = 20 ] || { echo "curl: missing --connect-timeout 20" >&2 ; exit 98 ; }
[ "$w" = 120 ] || { echo "curl: missing --max-time 120" >&2 ; exit 98 ; }
[ "$l" = 1 ] || { echo "curl: missing --speed-limit 1" >&2 ; exit 98 ; }
[ "$s" = 30 ] || { echo "curl: missing --speed-time 30" >&2 ; exit 98 ; }
echo call >> "$d/calls"
]=])
set(tooling_curl_transient [=[
[ "$(($(wc -l < "$d/calls")))" -gt 2 ] || exit 6
printf 'tool payload\n' > "$out"
]=])
set(tooling_curl_permanent "exit 22\n")
set(tooling_curl_hash "printf 'not the pinned payload\\n' > \"$out\"\n")
# One fake curl with the bounds check and one simulated failure, beside a throwaway pins row whose digest is right.
function(tooling_fetch_dir dir variant)
  file(MAKE_DIRECTORY ${dir}/shim)
  file(CONFIGURE OUTPUT ${dir}/shim/curl CONTENT "${tooling_curl_head}${tooling_curl_${variant}}"
    @ONLY NEWLINE_STYLE UNIX)
  file(CHMOD ${dir}/shim/curl PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
    WORLD_READ WORLD_EXECUTE)
  file(CONFIGURE OUTPUT ${dir}/pins.txt
    CONTENT "payload 1 https://example.invalid/payload.txt ${tooling_digest}\n" @ONLY NEWLINE_STYLE UNIX)
endfunction()
# The wrapper clears the call count and destination, runs with the shim first on PATH, then asserts the call count so a
# retry that did not happen cannot pass on the exit status alone.
set(tooling_pins_run [=[
cd "$1" && rm -rf shim/calls dest
PATH="$PWD/shim:$PATH" PINS=pins.txt FETCH_PIN_RETRY_DELAY=0 sh "$2" payload dest
rc=$?
n=$(($(wc -l < shim/calls)))
echo "calls=$n"
[ "$n" -eq "$3" ] || exit 97
exit "$rc"
]=])
set(tooling_wla_run [=[
cd "$1" && rm -rf shim/calls dest
PATH="$PWD/shim:$PATH" FETCH_PIN_RETRY_DELAY=0 "$4" -DNAME=payload -DPINS=pins.txt -DDEST=dest -P "$2"
rc=$?
n=$(($(wc -l < shim/calls)))
echo "calls=$n"
[ "$n" -eq "$3" ] || exit 97
exit "$rc"
]=])
function(tooling_fetch_case name driver variant code calls regex)
  set(dir ${tooling}/fetch_${name})
  tooling_fetch_dir(${dir} ${variant})
  if(driver STREQUAL wla)
    set(script "${tooling_wla_run}")
    set(target ${PROJECT_SOURCE_DIR}/cmake/WlaDx.cmake)
  else()
    set(script "${tooling_pins_run}")
    set(target ${PROJECT_SOURCE_DIR}/scripts/fetch-pin.sh)
  endif()
  set(cmd ${tooling_sh} -c "${script}" sh ${dir} ${target} ${calls} ${CMAKE_COMMAND})
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=${code} "-DREGEX=${regex}" -P ${tooling_expect}
    LABELS policy TIMEOUT 30)
endfunction()
# The existing names stay, so the inventory is unchanged: the WLA-DX driver proves the script-mode delegation reaches
# fetch-pin.sh, and the pins driver exercises fetch-pin.sh directly.
tooling_fetch_case(policy.wla_fetch.transient wla transient 0 3 "calls=3")
tooling_fetch_case(policy.wla_fetch.permanent wla permanent 1 1 "download failed")
tooling_fetch_case(policy.wla_fetch.hash wla hash 1 1 "sha256 mismatch")
tooling_fetch_case(policy.pins.retry pins transient 0 3 "calls=3")
tooling_fetch_case(policy.pins.permanent pins permanent 1 1 "download failed")

# Fault prevented: a library run that stamps core= from a tree that is not a commit, and a refusal that fires on a
# .planning edit, an untracked file or a clean tree. Four throwaway repositories, one per case so parallel runs share
# nothing, each committed clean and holding the script, its helper, a header-only ledger at the tracked path, a tracked
# file and a tracked .planning file. The change is applied at test time after a reset, so a rerun is not polluted by what
# an earlier run wrote. The controls pass when the run was not refused; it may fail later for lack of a real library,
# which is not what they assert.
# Timeout: 60 s; 2 x 2.06 s, slowest of 7 runs, run 48475404538.
set(tooling_empty ${tooling}/empty)
file(MAKE_DIRECTORY ${tooling_empty})
file(STRINGS ${PROJECT_SOURCE_DIR}/tests/compat/ledger.csv tooling_header LIMIT_COUNT 1)
set(tooling_dirty_run [=[
cd "$1" && [ -d .git ] || exit 1
git checkout -q -- .
rm -rf build new.txt
if [ "$2" = refuses ]
then echo changed >> notes.txt
fi
if [ "$2" = planning ]
then echo changed >> .planning/x
fi
if [ "$2" = untracked ]
then echo new > new.txt
fi
sh scripts/library.sh run
rc=$?
echo "library exit $rc"
exit "$rc"
]=])
# The repositories hold copies, so an edit to any of these scripts must reconfigure before the controls run.
set_property(DIRECTORY ${PROJECT_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${PROJECT_SOURCE_DIR}/scripts/library.sh ${PROJECT_SOURCE_DIR}/scripts/compat-common.sh
  ${PROJECT_SOURCE_DIR}/scripts/milestone-close.sh)
function(tooling_dirty case)
  set(repo ${tooling}/dirty_${case})
  file(COPY ${PROJECT_SOURCE_DIR}/scripts/library.sh ${PROJECT_SOURCE_DIR}/scripts/compat-common.sh DESTINATION ${repo}/scripts)
  file(CONFIGURE OUTPUT ${repo}/tests/compat/ledger.csv CONTENT "${tooling_header}\n" @ONLY NEWLINE_STYLE UNIX)
  file(CONFIGURE OUTPUT ${repo}/notes.txt CONTENT "notes\n" @ONLY NEWLINE_STYLE UNIX)
  file(CONFIGURE OUTPUT ${repo}/.planning/x CONTENT "plan\n" @ONLY NEWLINE_STYLE UNIX)
  execute_process(COMMAND ${GIT_EXECUTABLE} init -q WORKING_DIRECTORY ${repo} COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${GIT_EXECUTABLE} config core.autocrlf false WORKING_DIRECTORY ${repo} COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${GIT_EXECUTABLE} add -A WORKING_DIRECTORY ${repo} COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${CMAKE_COMMAND} -E env ${tooling_id} ${GIT_EXECUTABLE} -c commit.gpgsign=false commit -qm base
    WORKING_DIRECTORY ${repo} COMMAND_ERROR_IS_FATAL ANY)
  # The default, tracked ledger path must be the one in use, and results stay under the repository's own build directory.
  set(cmd ${CMAKE_COMMAND} -E env --unset=COGMASTER_LEDGER --unset=COGMASTER_PAGE --unset=COGMASTER_CATALOG
    --unset=COGMASTER_LIBRARY_OUT COGMASTER_ROM_DIR=${tooling_empty} ${tooling_sh} -c "${tooling_dirty_run}" sh ${repo} ${case})
  if(case STREQUAL refuses)
    string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
    cogmaster_add_test(NAME policy.library_dirty.refuses
      COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=2 "-DREGEX=tracked changes outside[ \n]+[.]planning" -P ${tooling_expect}
      LABELS policy TIMEOUT 60)
  else()
    cogmaster_add_test(NAME policy.library_dirty.${case} COMMAND ${cmd} LABELS policy TIMEOUT 60)
    set_tests_properties(policy.library_dirty.${case} PROPERTIES
      PASS_REGULAR_EXPRESSION "library exit [0-9]+" FAIL_REGULAR_EXPRESSION "tracked changes outside")
  endif()
endfunction()
foreach(tooling_case IN ITEMS refuses planning untracked clean)
  tooling_dirty(${tooling_case})
endforeach()

# Fault prevented: a milestone-close check that reports all ok over a dirty tree or an off remote state, or that turns a
# failed gh call into ok. One throwaway repository holds a copy of the script, a notes file and the release manifest, with
# a remote-tracking main at its commit. A fake gh outside it answers the release and main check-run queries and the
# releases list as raw JSON and runs the script's own jq over them, so the name and rehearsal filters are exercised; it
# answers the other requests already filtered and refuses one it does not know, so a request the script adds without an
# answer turns the baseline into unknown. The driver resets the tree, applies one change, runs the script with the fake
# first on PATH and asserts the exit status and the row by tolerant pattern.
# Timeout: 60 s; 2 x 29.90 s, slowest of 7 runs, run 48475404538.
set(tooling_close ${tooling}/close)
set(tooling_close_gh [=[
#!/bin/sh
c=${CLOSE_CASE-}
[ "$c" != offline ] || exit 1
[ "$1" != repo ] || { echo o/r ; exit 0 ; }
p=
f=
prev=
for a
do
  case $prev in --jq) f=$a ;; esac
  case $a in repos/* | search/*) p=$a ;; esac
  prev=$a
done
jqf() { printf '%s\n' "$1" | "$JQ" -r "$f"; }
case $p in
  repos/o/r/commits/main) git rev-parse HEAD ;;
  repos/o/r/commits/v*/check-runs?*)
    case $c in
      tag_ci_fail) jqf '{"check_runs":[{"name":"release-ci / CI required","conclusion":"failure"}]}' ;;
      missing) jqf '{"check_runs":[]}' ;;
      *) jqf '{"check_runs":[{"name":"CI required","conclusion":"failure"},{"name":"release-ci / CI required","conclusion":"success"}]}' ;;
    esac ;;
  repos/o/r/commits/*/check-runs?*)
    case $c in
      red_ci) jqf '{"check_runs":[{"name":"CI required","conclusion":"failure"}]}' ;;
      pending) jqf '{"check_runs":[{"name":"CI required","status":"in_progress"}]}' ;;
      *) jqf '{"check_runs":[{"name":"CI required","conclusion":"success"}]}' ;;
    esac ;;
  repos/o/r/pulls?*) [ "$c" = open_pr ] && echo 1 || echo 0 ;;
  repos/o/r/releases/latest) case $c in release_tag|share_unknown) echo v0.0.9 ;; *) echo v0.1.0 ;; esac ;;
  repos/o/r/releases)
    case $c in
      stuck_draft) jqf '[{"id":123,"tag_name":"v0.1.0","draft":true}]' ;;
      rehearsal_draft) jqf '[{"id":124,"tag_name":"rehearsal-1-1","draft":true}]' ;;
      *) jqf '[]' ;;
    esac ;;
  repos/o/r/compare/*) [ "$c" = unreleased ] && echo 2 || echo 0 ;;
  search/issues*) [ "$c" = release_pr ] && echo 1 || echo 0 ;;
  *) exit 1 ;;
esac
exit 0
]=])
set(tooling_close_run [=[
cd "$1" && [ -d .git ] || exit 1
PATH=$(cd "$2" && pwd):$PATH
export PATH
JQ=$3
export JQ
fail=0
# check <case> <exit status> <pattern>...
check() {
  c=$1 want=$2
  shift 2
  git checkout -q -- .
  rm -f new.txt
  case $c in
    tracked) echo changed >> notes.txt ;;
    untracked) echo new > new.txt ;;
  esac
  rc=0
  out=$(CLOSE_CASE=$c sh scripts/milestone-close.sh 2>&1) || rc=$?
  bad=0
  [ "$rc" -eq "$want" ] || bad=1
  for pattern in "$@"
  do
    printf '%s\n' "$out" | grep -Eq "$pattern" || bad=1
  done
  if [ "$bad" -eq 0 ]
  then
    echo "case $c ok"
  else
    echo "case $c FAILED $rc"
    printf '%s\n' "$out"
    fail=1
  fi
}
check baseline 0 '^close-check: all ok$' '^share +report +source 1, verification 1, docs 1'
check tracked 1 '^tree +off'
check untracked 1 '^tree +off'
check open_pr 1 '^open-prs +off'
check red_ci 1 '^main-ci +off'
check release_tag 1 '^release +off'
check stuck_draft 1 '^release +off'
check rehearsal_draft 0 '^release +ok'
check two_check 0 '^release +ok'
check tag_ci_fail 1 '^release +off'
check missing 2 '^release +unknown' 'close-check: 0 off, 1 unknown'
check release_pr 1 '^release-pr +off'
check unreleased 1 '^unreleased +off'
check share_unknown 1 '^release +off' '^share +report +unknown range v0.0.9' 'close-check: 1 off, 0 unknown'
check pending 2 '^main-ci +unknown' 'close-check: 0 off, 1 unknown'
check offline 2 '^open-prs +unknown' 'close-check: 0 off,'
# The readable but empty range: BASE names a tag at HEAD, so every path set reports zero.
rc=0
out=$(BASE=v0.2.0 CLOSE_CASE=baseline sh scripts/milestone-close.sh 2>&1) || rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -Eq '^share +report +source 0, verification 0, docs 0'
then
  echo "case base_override ok"
else
  echo "case base_override FAILED $rc"
  printf '%s\n' "$out"
  fail=1
fi
exit "$fail"
]=])
set(tooling_close_repo ${tooling_close}/repo)
file(COPY ${PROJECT_SOURCE_DIR}/scripts/milestone-close.sh DESTINATION ${tooling_close_repo}/scripts)
file(CONFIGURE OUTPUT ${tooling_close_repo}/notes.txt CONTENT "notes\n" @ONLY NEWLINE_STYLE UNIX)
file(CONFIGURE OUTPUT ${tooling_close_repo}/.release-please-manifest.json CONTENT "{\n  \".\": \"0.1.0\"\n}\n"
  @ONLY NEWLINE_STYLE UNIX)
execute_process(COMMAND ${GIT_EXECUTABLE} init -q WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${GIT_EXECUTABLE} symbolic-ref HEAD refs/heads/main
  WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${GIT_EXECUTABLE} config core.autocrlf false WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${GIT_EXECUTABLE} add -A WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} -E env ${tooling_id} ${GIT_EXECUTABLE} -c commit.gpgsign=false commit -qm base
  WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
# A tag at the base commit gives the share line a readable default range; one added line
# in each path set after it is what the baseline case counts.
execute_process(COMMAND ${GIT_EXECUTABLE} tag v0.1.0
  WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
file(CONFIGURE OUTPUT ${tooling_close_repo}/src/x.c CONTENT "int x;\n" @ONLY NEWLINE_STYLE UNIX)
file(CONFIGURE OUTPUT ${tooling_close_repo}/tests/x.t CONTENT "test\n" @ONLY NEWLINE_STYLE UNIX)
file(CONFIGURE OUTPUT ${tooling_close_repo}/docs/x.md CONTENT "doc\n" @ONLY NEWLINE_STYLE UNIX)
execute_process(COMMAND ${GIT_EXECUTABLE} add -A WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} -E env ${tooling_id} ${GIT_EXECUTABLE} -c commit.gpgsign=false commit -qm post
  WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${GIT_EXECUTABLE} tag v0.2.0
  WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
# A remote-tracking main at the post-tag commit lets git show origin/main:... answer without a remote.
execute_process(COMMAND ${GIT_EXECUTABLE} update-ref refs/remotes/origin/main HEAD
  WORKING_DIRECTORY ${tooling_close_repo} COMMAND_ERROR_IS_FATAL ANY)
file(CONFIGURE OUTPUT ${tooling_close}/shim/gh CONTENT "${tooling_close_gh}" @ONLY NEWLINE_STYLE UNIX)
file(CHMOD ${tooling_close}/shim/gh PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
  WORLD_READ WORLD_EXECUTE)
file(CONFIGURE OUTPUT ${tooling_close}/run.sh CONTENT "${tooling_close_run}" @ONLY NEWLINE_STYLE UNIX)
# Timeout: 180 s. The driver runs 13 cases and each milestone-close.sh call makes nine
# gh calls, every one a fresh shell plus a jq start; on the emulated windows-arm64 runner
# that exceeded 60 s in release run 50601730133 (the only failing leg), while every other
# leg passed inside it. 3 x 60 s, the failed run's own timeout as the measured basis.
cogmaster_add_test(NAME policy.milestone_close
  COMMAND ${tooling_sh} ${tooling_close}/run.sh ${tooling_close_repo} ${tooling_close}/shim ${tooling_jq}
  LABELS policy TIMEOUT 180)

# Fault prevented: a failed pull-request file listing read as a non-release path, so a change to the release pipeline
# skips its rehearsal and merges anyway. The driver feeds the classifier five listings: the sentinel alone, beside
# planning-only paths and beside a release-input path (all unknown), then two fetch-ok listings that stay false and
# true. Unknown takes precedence even when a release-input path was also listed.
# Timeout: 60 s floor; new test, no runs yet.
set(tooling_classify_run [=[
script=$1
n=0
check() {
  got=$(printf '%b' "$3" | sh "$script" "${4-2}" | tr '\n' ' ')
  if [ "$got" != "heavy=$1 release_inputs=$2 " ]
  then
    echo "policy.classify: want heavy=$1 release_inputs=$2, got $got for: $3"
    exit 1
  fi
  n=$((n + 1))
}
check true unknown '(listing failed)\n'
check true unknown '.planning/STATE.md\n(listing failed)\n'
check true unknown '.github/workflows/ci.yml\n(listing failed)\n'
check false false '.planning/STATE.md\n.planning/phases/01/a.md\n'
check true true '.github/workflows/ci.yml\n'
echo "policy.classify.unknown: $n lists"
]=])
set(tooling_classify ${tooling}/classify)
file(MAKE_DIRECTORY ${tooling_classify})
file(CONFIGURE OUTPUT ${tooling_classify}/run.sh CONTENT "${tooling_classify_run}" @ONLY NEWLINE_STYLE UNIX)
cogmaster_add_test(NAME policy.classify.unknown
  COMMAND ${tooling_sh} ${tooling_classify}/run.sh ${PROJECT_SOURCE_DIR}/scripts/classify-changes.sh
  LABELS policy TIMEOUT 60)

# Fault prevented: a release asset name holding a regex metacharacter passing the canonical check, and a leading-dash
# name read as a grep option, so the refusal is a usage error instead of a named refusal. Three throwaway dist trees
# hold the 18 canonical zips and six commit files; one carries an extra canonical-looking name with a character class,
# one a leading-dash name, and the third proves the canonical set still passes and writes SHA256SUMS.
# Timeout: 60 s floor; new test, no runs yet.
set(tooling_publish ${tooling}/publish_names)
file(REMOVE_RECURSE ${tooling_publish})
foreach(publish_case IN ITEMS meta dash clean)
  foreach(c IN ITEMS library runner libretro)
    foreach(o IN ITEMS linux macos windows)
      foreach(a IN ITEMS x64 arm64)
        file(WRITE ${tooling_publish}/${publish_case}/cogmaster-${c}-${o}-${a}.zip "")
      endforeach()
    endforeach()
  endforeach()
  foreach(leg RANGE 1 6)
    file(WRITE ${tooling_publish}/${publish_case}/legs/${leg}/commit.txt "fixture\n")
  endforeach()
endforeach()
file(WRITE "${tooling_publish}/meta/cogmaster-library-linux-x64[.]zip" "")
file(WRITE "${tooling_publish}/dash/-cogmaster-library-linux-x64.zip" "")
set(tooling_publish_run [=[
set -u
script=$1
dir=$2
fail=0
run_case() {
  title=$1
  d=$2
  want=$3
  want_name=${4-}
  out=$(EXPECTED_SHA=fixture sh "$script" prepare "$d" 2>&1)
  rc=$?
  if [ "$rc" -ne "$want" ]
  then
    echo "policy.publish.names_literal: $title exited $rc, want $want"
    printf '%s\n' "$out"
    fail=1
    return
  fi
  if [ -n "$want_name" ] && ! printf '%s\n' "$out" | grep -Fq -- "publish: unexpected $want_name"
  then
    echo "policy.publish.names_literal: $title did not name $want_name unexpected"
    printf '%s\n' "$out"
    fail=1
  fi
  if [ "$title" = dash ] && printf '%s\n' "$out" | grep -Eqi 'invalid option|usage:'
  then
    echo "policy.publish.names_literal: the leading-dash name reached grep as an option"
    printf '%s\n' "$out"
    fail=1
  fi
}
run_case metacharacter "$dir/meta" 1 'cogmaster-library-linux-x64[.]zip'
run_case dash "$dir/dash" 1 '-cogmaster-library-linux-x64.zip'
run_case clean "$dir/clean" 0
if [ ! -f "$dir/clean/SHA256SUMS" ]
then
  echo "policy.publish.names_literal: the canonical set wrote no SHA256SUMS"
  fail=1
fi
[ "$fail" -ne 0 ] || echo "policy.publish.names_literal: both hostile names refused by name, the canonical set passes"
exit "$fail"
]=])
file(CONFIGURE OUTPUT ${tooling_publish}/run.sh CONTENT "${tooling_publish_run}" NEWLINE_STYLE UNIX @ONLY)
cogmaster_add_test(NAME policy.publish.names_literal
  COMMAND ${tooling_sh} ${tooling_publish}/run.sh ${PROJECT_SOURCE_DIR}/scripts/publish.sh ${tooling_publish}
  LABELS policy TIMEOUT 60)

# Fault prevented: one transient upload failure stranding a release, or upload succeeding over a release with a
# missing, extra, empty or half-made asset, which the next step would publish for good. A fake gh keeps the assets as
# JSON, applies upload's own --jq filter with real jq, refuses a name that is already there as GitHub does, and fails
# the named POST as the case asks. It logs every POST and DELETE.
# Timeout: 360 s; 2 x 174.01 s, slowest of 2 runs, run 52600075187: windows-arm64 starts a process slowly, and each
# of the seven uploads starts a fake gh per API call, beside policy.publish.notes, which does the same.
set(tooling_upload ${tooling}/upload_retry)
file(REMOVE_RECURSE ${tooling_upload})
foreach(c IN ITEMS library runner libretro)
  foreach(o IN ITEMS linux macos windows)
    foreach(a IN ITEMS x64 arm64)
      file(WRITE ${tooling_upload}/dist/cogmaster-${c}-${o}-${a}.zip "${c}-${o}-${a}\n")
    endforeach()
  endforeach()
endforeach()
file(WRITE ${tooling_upload}/dist/SHA256SUMS "fixture\n")
set(tooling_upload_gh [=[
#!/bin/sh
[ "$1" = api ] || { echo "fake gh: unexpected $*" >&2 ; exit 1 ; }
shift
method=GET url= filter= input=
while [ $# -gt 0 ]
do
  case $1 in
    -X) method=$2 ; shift ;;
    --jq) filter=$2 ; shift ;;
    -H) shift ;;
    --input) input=$2 ; shift ;;
    *) url=$1 ;;
  esac
  shift
done
# jq reads and writes through the shell, so a native jq sees no shell path.
edit() {
  "@TOOLING_JQ@" -c "$@" < assets.json > next.json || exit 1
  mv next.json assets.json
}
add() {
  edit --arg n "$name" --arg s "$1" --argjson z "$2" \
    'if any(.[]; .name == $n) then error("already_exists") else . + [{id: (([.[].id] | max // 0) + 1), name: $n, state: $s, size: $z}] end'
}
case "$method $url" in
  "GET repos/o/r/releases/7") echo v1 ;;
  "GET repos/o/r/releases/7/assets?per_page=100") "@TOOLING_JQ@" -r "$filter" < assets.json | tr -d '\r' ;;
  "DELETE repos/o/r/releases/assets/"*)
    echo "DELETE ${url##*/}" >> calls.log
    edit --argjson i "${url##*/}" 'if any(.[]; .id == $i) then map(select(.id != $i)) else error("not found") end' ;;
  "POST https://uploads.github.com/repos/o/r/releases/7/assets?name="*)
    name=${url##*name=}
    echo "POST $name" >> calls.log
    size=$(($(wc -c < "$input")))
    mode=ok
    [ "$name" != "$FAKE_NAME" ] || mode=$FAKE_MODE
    case $mode in
      ok) add uploaded "$size" ;;
      flaky)
        if [ -f flaked ]
        then add uploaded "$size"
        else : > flaked ; add starter 0 ; exit 1
        fi ;;
      broken) add starter 0 ; exit 1 ;;
      empty) add uploaded 0 ;;
      starter) add starter "$size" ;;
    esac ;;
  *) echo "fake gh: unexpected $method $url" >&2 ; exit 1 ;;
esac
]=])
set(tooling_upload_run [=[
set -u
script=$1
cd "$2" || exit 1
fail=0
want=$(ls dist | LC_ALL=C sort)
bad() {
  echo "policy.publish.upload_retry: $case_name: $1"
  cat out calls.log
  fail=1
}
reset() {
  echo '[]' > assets.json
  : > calls.log
  rm -f flaked
}
# upload CASE MODE NAME WANT_STATUS: MODE applies to the POSTs of NAME only.
upload() {
  case_name=$1
  FAKE_MODE=$2 FAKE_NAME=$3
  export FAKE_MODE FAKE_NAME
  : > calls.log
  GITHUB_REPOSITORY=o/r UPLOAD_RETRY_DELAY=0 PATH="$PWD/shim:$PATH" sh "$script" upload v1 7 dist > out 2>&1
  rc=$?
  [ "$rc" -eq "$4" ] || bad "exited $rc, want $4"
}
calls() {
  n=$(grep -c -e "^$1" calls.log)
  [ "$n" -eq "$2" ] || bad "$n lines start with '$1', want $2"
}
# Nineteen assets and no more, and the uploaded non-empty names are the nineteen files.
complete() {
  got=$("@TOOLING_JQ@" -r '.[] | select(.state == "uploaded" and .size > 0) | .name' < assets.json | tr -d '\r' | LC_ALL=C sort)
  n=$("@TOOLING_JQ@" length < assets.json | tr -d '\r')
  if [ "$n" -ne 19 ] || [ "$got" != "$want" ]
  then
    bad "the release holds $n assets, not the complete set"
  fi
}
says() {
  grep -Fq -e "$1" out || bad "no message '$1'"
}
once=cogmaster-runner-linux-x64.zip
never=cogmaster-library-windows-arm64.zip
incomplete='publish: release 7 does not hold exactly the 18 archives and SHA256SUMS'

reset
upload 'fails once' flaky "$once" 0
calls "POST $once" 2
calls 'POST ' 20
calls 'DELETE ' 1
complete

upload 'run again over a complete set' ok none 0
calls 'POST ' 19
calls 'DELETE ' 19
complete

reset
upload 'always fails' broken "$never" 1
calls "POST $never" 3
calls 'DELETE ' 2
says "publish: cannot upload $never"

upload 'run again over a part of the set' ok none 0
complete

reset
upload 'stored empty' empty "$once" 1
says "$incomplete"

reset
upload 'left half-made' starter "$once" 1
says "$incomplete"

reset
# Nineteen good names beside one half-made stray: only the count of assets can refuse it.
echo '[{"id":1,"name":"stray.zip","state":"starter","size":0}]' > assets.json
upload 'a half-made stray' ok none 1
says "$incomplete"

[ "$fail" -ne 0 ] || echo "policy.publish.upload_retry: seven uploads, a transient failure retried and an incomplete set refused"
exit "$fail"
]=])
set(TOOLING_JQ ${tooling_jq})
file(CONFIGURE OUTPUT ${tooling_upload}/shim/gh CONTENT "${tooling_upload_gh}" @ONLY NEWLINE_STYLE UNIX)
file(CHMOD ${tooling_upload}/shim/gh PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
  WORLD_READ WORLD_EXECUTE)
file(CONFIGURE OUTPUT ${tooling_upload}/run.sh CONTENT "${tooling_upload_run}" @ONLY NEWLINE_STYLE UNIX)
cogmaster_add_test(NAME policy.publish.upload_retry
  COMMAND ${tooling_sh} ${tooling_upload}/run.sh ${PROJECT_SOURCE_DIR}/scripts/publish.sh ${tooling_upload}
  LABELS policy TIMEOUT 360)

# Fault prevented: a release whose notes omit or guess the behaviour revision or who loads older states, so a host
# learns of a lost state only after updating. A copy of publish.sh runs in a scratch tree with a crafted header per
# case. A fake gh serves the release, two pages of the release list and one header per tag, applies the script's own
# --jq filters with real jq and keeps each PATCH body. The release before v9.11.0 is v9.10.0, on the second page: a
# draft, a prerelease, another shape of tag, a higher release and v9.2.0, which sorts after it as text, all carry
# state format 99. As GitHub does, the fake leaves a draft untagged after an edit that sends no tag_name, which
# publishing would then make permanent.
# Timeout: 300 s; 2 x 135.66 s, slowest of 2 runs, run 52602597456: windows-arm64, where each run of notes starts
# a fake gh per API call.
set(tooling_notes ${tooling}/notes)
file(REMOVE_RECURSE ${tooling_notes})
set(tooling_notes_gh [=[
#!/bin/sh
[ "$1" = api ] || { echo "fake gh: unexpected $*" >&2 ; exit 1 ; }
shift
method=GET url= filter= accept= body= tag= paginate=
while [ $# -gt 0 ]
do
  case $1 in
    -X) method=$2 ; shift ;;
    --jq) filter=$2 ; shift ;;
    -H) accept=$2 ; shift ;;
    -F|-f)
      case $2 in
        body=@*) body=${2#body=@} ;;
        tag_name=*) tag=${2#tag_name=} ;;
        *) echo "fake gh: unexpected field $2" >&2 ; exit 1 ;;
      esac
      shift ;;
    --paginate) paginate=1 ;;
    *) url=$1 ;;
  esac
  shift
done
query() { "@TOOLING_JQ@" -r "$filter" < "$1" | tr -d '\r' ; }
case "$method $url" in
  "GET repos/o/r/releases/7")
    [ "$FAKE_FAIL" != release ] || exit 1
    query release.json ;;
  "GET repos/o/r/releases?per_page=100")
    [ "$FAKE_FAIL" != list ] || exit 1
    query page1.json
    [ -z "$paginate" ] || query page2.json ;;
  "GET repos/o/r/contents/include/cogmaster.h?ref="*)
    [ "$FAKE_FAIL" != header ] || exit 1
    [ "$accept" = 'Accept: application/vnd.github.raw+json' ] || { echo "fake gh: not asked for the raw file" >&2 ; exit 1 ; }
    cat "headers/${url##*ref=}.h" ;;
  "PATCH repos/o/r/releases/7")
    [ "$FAKE_FAIL" != patch ] || exit 1
    echo PATCH >> calls.log
    [ -n "$body" ] || { echo "fake gh: the body is not read from a file" >&2 ; exit 1 ; }
    cp "$body" patched.md
    [ -n "$tag" ] && [ "$FAKE_FAIL" != retag ] || tag=untagged-0123
    "@TOOLING_JQ@" -c --rawfile b patched.md --arg t "$tag" '.body = $b | .tag_name = $t' < release.json > next.json || exit 1
    mv next.json release.json
    [ -z "$filter" ] || query release.json ;;
  *) echo "fake gh: unexpected $method $url" >&2 ; exit 1 ;;
esac
]=])
set(tooling_notes_run [=[
set -u
script=$1
cd "$2" || exit 1
mkdir -p tree/scripts tree/include headers
cp "$script" tree/scripts/publish.sh
fail=0
: > out
bad() {
  echo "policy.publish.notes: $case_name: $1"
  cat out
  fail=1
}
# header FILE FORMAT REVISION FLOOR: '-' leaves that definition out.
header() {
  : > "$1"
  [ "$2" = - ] || echo "#define COGMASTER_STATE_FORMAT_VERSION $2" >> "$1"
  [ "$3" = - ] || echo "#define COGMASTER_BEHAVIOUR_REVISION $3" >> "$1"
  [ "$4" = - ] || echo "#define COGMASTER_STATE_OLDEST_BEHAVIOUR $4" >> "$1"
}
cat > page1.json <<'EOF'
[{"tag_name":"v9.12.0","draft":false,"prerelease":false},
 {"tag_name":"v9.11.0","draft":true,"prerelease":false},
 {"tag_name":"v9.10.2","draft":true,"prerelease":false},
 {"tag_name":"v9.10.1","draft":false,"prerelease":true},
 {"tag_name":"v9.10.9-rc1","draft":false,"prerelease":false},
 {"tag_name":"v9.2.0","draft":false,"prerelease":false}]
EOF
cat > page2.json <<'EOF'
[{"tag_name":"v9.10.0","draft":false,"prerelease":false},
 {"tag_name":"rehearsal-1-1","draft":false,"prerelease":false}]
EOF
for t in v9.12.0 v9.11.0 v9.10.2 v9.10.1 v9.10.9-rc1 v9.2.0 rehearsal-1-1
do
  header "headers/$t.h" 99 34 30
done
# reset TAG BODY: the release as GitHub holds it. BODY is a JSON value.
reset() {
  fake=
  printf '{"tag_name":"%s","body":%s}\n' "$1" "$2" > release.json
  : > calls.log
  rm -f patched.md
}
# notes TAG WANT: WANT is ok or refused.
notes() {
  GITHUB_REPOSITORY=o/r RUNNER_TEMP="$PWD" FAKE_FAIL=$fake PATH="$PWD/shim:$PATH" \
    sh tree/scripts/publish.sh notes "$1" 7 > out 2>&1
  rc=$?
  if [ "$2" = ok ]
  then
    [ "$rc" -eq 0 ] || bad "exited $rc, want 0"
  else
    [ "$rc" -ne 0 ] || bad "exited 0, want a refusal"
  fi
}
patches() {
  n=$(grep -c PATCH calls.log)
  [ "$n" -eq "$1" ] || bad "$n PATCH calls, want $1"
}
same='Behaviour revision: unchanged (34)'
moved='Behaviour revision: changed (34 -> 35)'
format='Older states load: no (state format 20 -> 21)'
raised='Older states load: no (behaviour floor raised to 35)'
every='Older states load: yes, in every host'
caveat='A cartridge whose board or RAM size changed may still be refused.'
from() {
  echo "Older states load: yes, from behaviour revision $1, in the RetroArch core and hosts that use the older-state load"
}
# block LINE1 LINE2 [CAVEAT]
block() {
  echo '<!-- states:begin -->'
  echo "$1"
  echo "$2"
  [ -z "${3:-}" ] || echo "$3"
  echo '<!-- states:end -->'
}
# The tag the release carries now.
tagged() {
  "@TOOLING_JQ@" -r .tag_name < release.json | tr -d '\r'
}
# holds FILE TAG: patched.md is exactly FILE, and the release still carries TAG.
holds() {
  cmp -s "$1" patched.md || { bad 'the body differs' ; cat patched.md ; }
  [ "$(tagged)" = "${2:-v9.11.0}" ] || bad "the release is now $(tagged)"
}
# row CASE PREVIOUS(format revision floor) CURRENT(format revision floor) LINE1 LINE2 CAVEAT
row() {
  case_name=$1
  header headers/v9.10.0.h $2
  header tree/include/cogmaster.h $3
  reset v9.11.0 null
  notes v9.11.0 ok
  patches 1
  block "$4" "$5" "$6" > want.md
  holds want.md
  grep -Fqx -e "$4" out && grep -Fqx -e "$5" out || bad 'the lines are not in the log'
}
row 'format over an equal revision' '20 34 30' '21 34 30' "$same" "$format" ''
row 'format over a raised floor' '20 34 30' '21 35 35' "$moved" "$format" ''
row 'floor above the previous revision' '20 34 30' '20 35 35' "$moved" "$raised" ''
row 'nothing moved' '20 34 30' '20 34 30' "$same" "$every" "$caveat"
row 'nothing moved, no earlier floor' '20 34 -' '20 34 30' "$same" "$every" "$caveat"
row 'revision moved' '20 34 30' '20 35 30' "$moved" "$(from 30)" "$caveat"
row 'revision moved, no earlier floor' '20 34 -' '20 35 30' "$moved" "$(from 30)" "$caveat"
row 'floor raised under an equal revision' '20 34 30' '20 34 32' "$same" "$(from 32)" "$caveat"
row 'floor raised and revision moved' '20 34 30' '20 35 32' "$moved" "$(from 32)" "$caveat"

header headers/v9.10.0.h 20 34 30
header tree/include/cogmaster.h 20 34 30

case_name='a body already there'
reset v9.11.0 '"## Changes\n\n* one"'
notes v9.11.0 ok
patches 1
{ printf '## Changes\n\n* one\n\n' ; block "$same" "$every" "$caveat" ; } > want.md
holds want.md

case_name='run again'
: > calls.log
cp release.json before.json
notes v9.11.0 ok
patches 0
cmp -s before.json release.json || bad 'the release changed'

case_name='a rehearsal takes the highest release'
header headers/v9.12.0.h 20 33 30
reset rehearsal-2-1 null
notes rehearsal-2-1 ok
block 'Behaviour revision: changed (33 -> 34)' "$(from 30)" "$caveat" > want.md
holds want.md rehearsal-2-1
header headers/v9.12.0.h 99 34 30

# GitHub drops the tag although it was sent: the run must stop before anything publishes the release.
case_name='the edit left the release untagged'
reset v9.11.0 null
fake=retag
notes v9.11.0 refused
patches 1

# refused CASE: nothing is written and nothing is changed.
refused() {
  case_name=$1
  notes "${2:-v9.11.0}" refused
  patches 0
}
for current in '- 34 30' '20 - 30' '20 34 -' '20 34 thirty'
do
  header tree/include/cogmaster.h $current
  reset v9.11.0 null
  refused "this header: $current"
done
header tree/include/cogmaster.h 20 34 30
for previous in '- 34 30' '20 - 30' '20 34 thirty'
do
  header headers/v9.10.0.h $previous
  reset v9.11.0 null
  refused "the previous header: $previous"
done
header headers/v9.10.0.h 20 34 30
reset v9.2.0 null
refused 'no earlier release' v9.2.0
reset v9.10.0 null
refused 'another release id'
for f in release list header patch
do
  reset v9.11.0 null
  fake=$f
  refused "gh fails: $f"
done

[ "$fail" -ne 0 ] || echo "policy.publish.notes: nine states lines, one block a release, and nothing written when a value cannot be read"
exit "$fail"
]=])
file(CONFIGURE OUTPUT ${tooling_notes}/shim/gh CONTENT "${tooling_notes_gh}" @ONLY NEWLINE_STYLE UNIX)
file(CHMOD ${tooling_notes}/shim/gh PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
  WORLD_READ WORLD_EXECUTE)
file(CONFIGURE OUTPUT ${tooling_notes}/run.sh CONTENT "${tooling_notes_run}" @ONLY NEWLINE_STYLE UNIX)
cogmaster_add_test(NAME policy.publish.notes
  COMMAND ${tooling_sh} ${tooling_notes}/run.sh ${PROJECT_SOURCE_DIR}/scripts/publish.sh ${tooling_notes}
  LABELS policy TIMEOUT 300)

# Fault prevented: a duration line with the run count and the job minutes separated by no space after the comma. The
# input sums three CI runs' jobs to 648 s (10.8 minutes) and one Nightly run's job to 780 s (13 minutes).
# Timeout: 60 s floor; new test, no runs yet.
set(tooling_digest ${tooling}/digest)
file(MAKE_DIRECTORY ${tooling_digest})
file(CONFIGURE OUTPUT ${tooling_digest}/duration.json NEWLINE_STYLE UNIX @ONLY CONTENT [=[
{
  "runs": [
    {"id": 1, "workflow": "CI", "run_attempt": 1},
    {"id": 2, "workflow": "CI", "run_attempt": 1},
    {"id": 3, "workflow": "CI", "run_attempt": 1},
    {"id": 4, "workflow": "Nightly", "run_attempt": 1}
  ],
  "jobs": [
    {"run_id": 1, "name": "build (linux-x64)", "conclusion": "success", "started_at": "2026-11-02T10:00:00Z", "completed_at": "2026-11-02T10:03:36Z"},
    {"run_id": 2, "name": "build (linux-x64)", "conclusion": "success", "started_at": "2026-11-03T10:00:00Z", "completed_at": "2026-11-03T10:03:36Z"},
    {"run_id": 3, "name": "build (linux-x64)", "conclusion": "success", "started_at": "2026-11-04T10:00:00Z", "completed_at": "2026-11-04T10:03:36Z"},
    {"run_id": 4, "name": "bench (linux-x64)", "conclusion": "success", "started_at": "2026-11-05T04:00:00Z", "completed_at": "2026-11-05T04:13:00Z"}
  ],
  "failed_attempts": [],
  "timeouts": {},
  "nightly_issues": [],
  "pulls": []
}
]=])
set(tooling_digest_duration_run [=[
set -u
sh "$1" < "$2" > "$3" || exit 1
if ! grep -Fq '3 runs, 10.8 job minutes' "$3"
then
  echo "policy.digest.duration: no '3 runs, 10.8 job minutes'"
  cat "$3"
  exit 1
fi
if ! grep -Fq '1 run, 13 job minutes' "$3"
then
  echo "policy.digest.duration: no '1 run, 13 job minutes'"
  cat "$3"
  exit 1
fi
echo "policy.digest.duration: 648 s over three runs prints 10.8, 780 s over one run prints 13"
]=])
file(CONFIGURE OUTPUT ${tooling_digest}/duration_run.sh CONTENT "${tooling_digest_duration_run}" NEWLINE_STYLE UNIX @ONLY)
cogmaster_add_test(NAME policy.digest.duration
  COMMAND ${tooling_sh} ${tooling_digest}/duration_run.sh ${PROJECT_SOURCE_DIR}/scripts/digest.sh
    ${tooling_digest}/duration.json ${tooling_digest}/duration.md
  LABELS policy TIMEOUT 60)

# Fault prevented: a job key carrying a trailing comment read as no key, so its timeout margin is never checked. The
# display name must still win over the key, so a commented key with a name is asserted too.
# Timeout: 60 s floor; new test, no runs yet.
file(CONFIGURE OUTPUT ${tooling_digest}/comment.yml NEWLINE_STYLE UNIX @ONLY CONTENT [=[
name: Sample
on: push
jobs:
  plain:  # note
    timeout-minutes: 9
  ci-required:  # the key differs from the name
    name: CI required
    timeout-minutes: 4
]=])
set(tooling_digest_timeouts_run [=[
set -u
sh "$1" timeouts "$2" > "$3" || exit 1
"$4" -e '."CI required" == 4 and .plain == 9' "$3" || {
  echo "policy.digest.timeouts: a commented job key or its display name was not read"
  cat "$3"
  exit 1
}
echo "policy.digest.timeouts: a commented key gives plain 9 and the display name gives CI required 4"
]=])
file(CONFIGURE OUTPUT ${tooling_digest}/timeouts_run.sh CONTENT "${tooling_digest_timeouts_run}" NEWLINE_STYLE UNIX @ONLY)
cogmaster_add_test(NAME policy.digest.timeouts
  COMMAND ${tooling_sh} ${tooling_digest}/timeouts_run.sh ${PROJECT_SOURCE_DIR}/scripts/digest.sh
    ${tooling_digest}/comment.yml ${tooling_digest}/timeouts.json ${tooling_jq}
  LABELS policy TIMEOUT 60)

# Fault prevented: a list call silently truncated at the default page size. The scan is fed the real digest.yml with
# its first --limit 200 removed, so a scan that accepts every line fails here.
# Timeout: 60 s floor; new test, no runs yet.
file(READ ${PROJECT_SOURCE_DIR}/.github/workflows/digest.yml tooling_digest_yml)
string(FIND "${tooling_digest_yml}" "--limit 200" tooling_limit_at)
if(tooling_limit_at EQUAL -1)
  message(FATAL_ERROR "policy.digest.limit: digest.yml holds no --limit 200 to remove")
endif()
string(LENGTH "--limit 200" tooling_limit_len)
math(EXPR tooling_limit_end "${tooling_limit_at} + ${tooling_limit_len}")
string(SUBSTRING "${tooling_digest_yml}" 0 ${tooling_limit_at} tooling_limit_head)
string(SUBSTRING "${tooling_digest_yml}" ${tooling_limit_end} -1 tooling_limit_tail)
file(CONFIGURE OUTPUT ${tooling_digest}/no-limit.yml NEWLINE_STYLE UNIX @ONLY
  CONTENT "${tooling_limit_head}${tooling_limit_tail}")
set_property(DIRECTORY ${PROJECT_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${PROJECT_SOURCE_DIR}/.github/workflows/digest.yml)
set(tooling_cmd ${CMAKE_COMMAND} -DDOC=${tooling_digest}/no-limit.yml -DCHECK=digest
  -P ${PROJECT_SOURCE_DIR}/tests/cmake/repository.cmake)
string(REPLACE ";" "$<SEMICOLON>" tooling_cmd "${tooling_cmd}")
cogmaster_add_test(NAME policy.digest.limit
  COMMAND ${CMAKE_COMMAND} "-DCMD=${tooling_cmd}" -DCODE=1 "-DREGEX=list line without --limit"
    -P ${tooling_expect}
  LABELS policy TIMEOUT 60)

# Fault prevented: an auto-merge job that reports success without requesting a merge, requests one against a head it
# did not inspect, merges a major-zero update or a release input, proceeds against a draft or unmergeable pull
# request, loses a pull request whose mergeability is transiently UNKNOWN, fails a request GitHub already merged at
# the head, or mints an App token without both the contents and pull-requests write permissions auto-merge needs. A
# fake gh answers one inspection, the autoMergeRequest re-read and the diff from case files and records every merge
# argument list. The merge step body is extracted by its name (the workflow has more than one run block), found
# between its run: line and the first line indented less, and run with the fake first on PATH.
# Timeout: 60 s floor; new test, no runs yet.
set(tooling_dependabot ${tooling}/dependabot)
file(MAKE_DIRECTORY ${tooling_dependabot}/shim)
set(tooling_dependabot_gh [=[
#!/bin/sh
case "$1 $2" in
"pr view")
  case " $* " in
  *autoMergeRequest*) cat "$AUTOMERGE_FILE" ;;
  *)
    if [ -n "$VIEW_FILE_2" ]; then
      n=0; [ ! -f "$VIEW_COUNT" ] || n=$(cat "$VIEW_COUNT")
      n=$((n + 1)); printf '%s\n' "$n" > "$VIEW_COUNT"
      if [ "$n" -le "${VIEW_UNKNOWN_CALLS:-1}" ]; then cat "$VIEW_FILE"; else cat "$VIEW_FILE_2"; fi
    else
      cat "$VIEW_FILE"
    fi ;;
  esac ;;
"pr diff") cat "$DIFF_FILE" ;;
"pr merge") printf '%s\n' "$*" >> "$MERGE_LOG" ;;
*) echo "fake gh: unexpected $*" >&2 ; exit 1 ;;
esac
]=])
set(tooling_dependabot_run [=[
set -u
workflow=$1
shim=$2
work=$3
fail=0
rm -rf "$work"
mkdir -p "$work"
# The step name anchors the block because the workflow holds more than one run: |.
awk '/- name: Merge the minor-and-patch group or a non-major update/ { seen=1; next }
seen==1 && /^[ ]*run: \|$/ { match($0,/[^ ]/); runindent=RSTART-1; inblock=1; next }
inblock==1 {
  if ($0 ~ /^[ ]*$/) { print ""; next }
  match($0,/[^ ]/); ind=RSTART-1
  if (ind <= runindent) { exit }
  print substr($0, runindent+3)
}' "$workflow" > "$work/step.sh"
[ -s "$work/step.sh" ] || { echo "policy.dependabot.automerge: the merge step was not found"; exit 1; }
# enablePullRequestAutoMerge needs Contents write as well as Pull requests
# write; the token step must grant both and nothing else (repository.sh rejects
# an unexpected permission).
awk '/^      - id: app$/ { seen=1; next }
seen && /^      - / { exit }
seen { print }' "$workflow" > "$work/app-step.txt"
for perm in 'permission-contents: write' 'permission-pull-requests: write'
do
  grep -Fq "$perm" "$work/app-step.txt" ||
    { echo "policy.dependabot.automerge: the App token step lacks $perm"; fail=1; }
done
run_case() {
  name=$1
  title=$2
  state=$3
  draft=$4
  mergeable=$5
  mstate=$6
  head=$7
  expected=$8
  diff=$9
  wantrc=${10}
  wantmerge=${11}
  retry=${12:-}
  merged=${13:-}
  unknown=${14:-1}
  clockstep=${15:-5}
  rt=$work/$name
  mkdir -p "$rt"
  printf '{"title":"%s","headRefOid":"%s","mergeable":"%s","mergeStateStatus":"%s","isDraft":%s,"state":"%s"}\n' \
    "$title" "$head" "$mergeable" "$mstate" "$draft" "$state" > "$rt/view.json"
  view2=
  if [ "$retry" = yes ]
  then
    view2="$rt/view2.json"
    printf '{"title":"%s","headRefOid":"%s","mergeable":"MERGEABLE","mergeStateStatus":"CLEAN","isDraft":false,"state":"OPEN"}\n' \
      "$title" "$head" > "$view2"
  fi
  if [ "$expected" = null ] && [ -n "$merged" ]
  then printf '{"autoMergeRequest":null,"state":"%s","headRefOid":"%s"}\n' "$merged" "$head" > "$rt/auto.json"
  elif [ "$expected" = null ]
  then printf '{"autoMergeRequest":null}\n' > "$rt/auto.json"
  else printf '{"autoMergeRequest":{"expectedHeadOid":"%s"}}\n' "$expected" > "$rt/auto.json"
  fi
  printf '%b' "$diff" > "$rt/diff.txt"
  : > "$rt/merges"
  : > "$rt/viewcount"
  : > "$rt/clockcount"
  SHIM="$shim" STEP="$work/step.sh" \
    GITHUB_REPOSITORY=o/r PR=7 RUNNER_TEMP="$rt" \
    VIEW_FILE="$rt/view.json" VIEW_FILE_2="$view2" VIEW_COUNT="$rt/viewcount" \
    VIEW_UNKNOWN_CALLS="$unknown" CLOCK_COUNT="$rt/clockcount" CLOCK_STEP="$clockstep" \
    AUTOMERGE_FILE="$rt/auto.json" DIFF_FILE="$rt/diff.txt" MERGE_LOG="$rt/merges" \
    bash -e -c 'gh() { . "$SHIM/gh"; }; jq() { "@TOOLING_JQ@" "$@"; }; sleep() { :; }; date() { n=0; [ ! -f "$CLOCK_COUNT" ] || n=$(cat "$CLOCK_COUNT"); n=$((n + 1)); printf "%s\n" "$n" > "$CLOCK_COUNT"; echo $((n * CLOCK_STEP)); }; . "$STEP"' > "$rt/out" 2>&1
  rc=$?
  if [ "$rc" -ne "$wantrc" ]
  then echo "policy.dependabot.automerge: $name exited $rc, want $wantrc"; cat "$rt/out"; fail=1; return
  fi
  n=$(wc -l < "$rt/merges" | tr -d ' ')
  if [ "$wantmerge" = yes ]
  then
    if [ "$n" -eq 0 ]
    then echo "policy.dependabot.automerge: $name recorded no merge"; cat "$rt/out"; fail=1; return
    fi
    if ! grep -Fq -- "--match-head-commit $head" "$rt/merges"
    then echo "policy.dependabot.automerge: $name did not bind the request to $head"; cat "$rt/merges"; fail=1; return
    fi
    if ! grep -Fq -- "--auto" "$rt/merges"
    then echo "policy.dependabot.automerge: $name did not request --auto"; fail=1; return
    fi
  else
    if [ "$n" -ne 0 ]
    then echo "policy.dependabot.automerge: $name recorded a merge"; cat "$rt/merges"; fail=1; return
    fi
  fi
}
head=abc123
group='ci: bump actions/create-github-app-token from 3.3.0 to 3.4.0 in the minor-and-patch group'
run_case group "$group" OPEN false MERGEABLE CLEAN "$head" "$head" '.planning/STATE.md\n' 0 yes
run_case same_major 'Bump foo from 1.2 to 1.3' OPEN false MERGEABLE CLEAN "$head" "$head" 'src/x.c\n' 0 yes
run_case major_zero 'Bump foo from 0.5 to 0.6' OPEN false MERGEABLE CLEAN "$head" "$head" 'src/x.c\n' 0 no
run_case release_input "$group" OPEN false MERGEABLE CLEAN "$head" "$head" '.github/workflows/release.yml\n' 0 no
run_case draft "$group" OPEN true MERGEABLE CLEAN "$head" "$head" 'src/x.c\n' 0 no
run_case unmergeable "$group" OPEN false UNKNOWN CLEAN "$head" "$head" 'src/x.c\n' 0 no '' '' 1 30
run_case retry_unknown "$group" OPEN false UNKNOWN CLEAN "$head" "$head" 'src/x.c\n' 0 yes yes
run_case late_unknown "$group" OPEN false UNKNOWN CLEAN "$head" "$head" 'src/x.c\n' 0 yes yes '' 4
run_case dirty "$group" OPEN false MERGEABLE DIRTY "$head" "$head" 'src/x.c\n' 0 no
run_case conflicting "$group" OPEN false MERGEABLE CONFLICTING "$head" "$head" 'src/x.c\n' 0 no
run_case null_request "$group" OPEN false MERGEABLE CLEAN "$head" null 'src/x.c\n' 1 yes
run_case merged_immediately "$group" OPEN false MERGEABLE CLEAN "$head" null 'src/x.c\n' 0 yes '' MERGED
run_case moved_head "$group" OPEN false MERGEABLE CLEAN "$head" def456 'src/x.c\n' 1 yes
# The old fixed window is the control: against the same late-settling fixtures
# it breaks at the third UNKNOWN and refuses, so restoring it fails.
cat > "$work/control.sh" <<'CONTROL'
attempt=0
while :; do
  attempt=$((attempt + 1))
  gh pr view "$PR" --repo "$GITHUB_REPOSITORY" \
    --json title,headRefOid,mergeable,mergeStateStatus,isDraft,state > "$RUNNER_TEMP/ref.json"
  mergeable=$(jq -r .mergeable "$RUNNER_TEMP/ref.json")
  if [ "$mergeable" != UNKNOWN ] || [ "$attempt" -ge 3 ]; then
    break
  fi
  sleep 2
done
if [ "$mergeable" = MERGEABLE ]; then
  gh pr merge --auto --squash --match-head-commit "$(jq -r .headRefOid "$RUNNER_TEMP/ref.json")" \
    --repo "$GITHUB_REPOSITORY" "$PR"
fi
CONTROL
rt=$work/late_unknown
: > "$rt/control-viewcount"
: > "$rt/control-merges"
SHIM="$shim" CONTROL="$work/control.sh" \
  GITHUB_REPOSITORY=o/r PR=7 RUNNER_TEMP="$rt" \
  VIEW_FILE="$rt/view.json" VIEW_FILE_2="$rt/view2.json" VIEW_COUNT="$rt/control-viewcount" \
  VIEW_UNKNOWN_CALLS=4 \
  AUTOMERGE_FILE="$rt/auto.json" DIFF_FILE="$rt/diff.txt" MERGE_LOG="$rt/control-merges" \
  bash -e -c 'gh() { . "$SHIM/gh"; }; jq() { "@TOOLING_JQ@" "$@"; }; sleep() { :; }; . "$CONTROL"' > "$rt/control-out" 2>&1
rc=$?
if [ "$rc" -ne 0 ]
then echo "policy.dependabot.automerge: the old-loop control exited $rc, want 0"; cat "$rt/control-out"; fail=1
elif [ -s "$rt/control-merges" ]
then echo "policy.dependabot.automerge: the old-loop control merged the late-settling fixtures"; cat "$rt/control-merges"; fail=1
fi
[ "$fail" -ne 0 ] || echo "policy.dependabot.automerge: the App token grants contents and pull-requests write; group and 1.2 to 1.3 merge bound to the head; a pull request GitHub merged immediately at the head is success; major-zero, release input, draft, unmergeable, DIRTY and CONFLICTING refuse; an UNKNOWN mergeability polled to the deadline then merged or, if still UNKNOWN, refused; a late-settling pull request merges but the old fixed window refuses it; null and moved heads exit 1"
exit "$fail"
]=])
file(CONFIGURE OUTPUT ${tooling_dependabot}/shim/gh CONTENT "${tooling_dependabot_gh}" @ONLY NEWLINE_STYLE UNIX)
file(CHMOD ${tooling_dependabot}/shim/gh PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
  WORLD_READ WORLD_EXECUTE)
# The step calls bare jq; a function resolves it to the binary CMake found
# without a shim process per read.
set(TOOLING_JQ ${tooling_jq})
file(CONFIGURE OUTPUT ${tooling_dependabot}/run.sh CONTENT "${tooling_dependabot_run}" @ONLY NEWLINE_STYLE UNIX)
# 180 s: thirteen cases each spawn bash and source the fake gh; the sleep and
# date shims remove the real waits, but no fresh hosted read exists to lower
# the floor. windows-arm64 exceeded the old 60 s floor in run 48701642469
# (job 149702721071) while windows-x64 passed in 9 s.
cogmaster_add_test(NAME policy.dependabot.automerge
  COMMAND ${tooling_sh} ${tooling_dependabot}/run.sh
    ${PROJECT_SOURCE_DIR}/.github/workflows/dependabot-automerge.yml ${tooling_dependabot}/shim ${tooling_dependabot}/work
  LABELS policy TIMEOUT 180)

