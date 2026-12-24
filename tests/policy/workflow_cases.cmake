# Asserts that ci.yml's changes and hygiene jobs run base-commit copies of
# their gate programs and fail closed when the base is unreadable, and that
# release-ci's permissions cover the union of every ci.yml permission block.
# Fault prevented: a pull request that edits a gate is judged by its own head
# copy, and a new ci.yml job stops every release from starting.
#
# Dual mode: included at configure time it registers the tests; run with
# `cmake -DROOT=... [-DCI=...] [-DRELEASE=...] -DCHECK=<mode> -P` it performs
# the assertions, so the same file is both the registration and the check.
if(COMMAND cogmaster_add_test)
  cogmaster_add_test(NAME policy.gate_base_copy
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
      -DCI=${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml -DCHECK=gate_base_copy
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS hygiene policy TIMEOUT 30)
  # Fault prevented: a new ci.yml job whose permissions release-ci does not
  # grant, which stops every release from starting. The union of every ci.yml
  # permission block must fit the release-ci block.
  cogmaster_add_test(NAME policy.permissions_union
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
      -DCI=${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml
      -DRELEASE=${PROJECT_SOURCE_DIR}/.github/workflows/release.yml
      -DCHECK=permissions_union
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS hygiene policy TIMEOUT 30)
  set(perm_self ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
    -DCI=${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml
    -DRELEASE=${PROJECT_SOURCE_DIR}/.github/workflows/release.yml
    -DEXTRA=actions:read -DCHECK=permissions_union
    -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" perm_self "${perm_self}")
  cogmaster_add_test(NAME policy.permissions_union.self_test
    COMMAND ${CMAKE_COMMAND} "-DCMD=${perm_self}" -DCODE=1
      "-DREGEX=permissions_union: .*actions"
      -P ${CMAKE_CURRENT_LIST_DIR}/../cmake/expect_fail.cmake
    LABELS hygiene policy TIMEOUT 30)

  # Faults fed to the two gates, so neither can pass on a tree that breaks its
  # rule. The base-copy control removes the overlay's pull-request guard; the
  # union controls feed a commented entry and a release-ci that grants less
  # than a ci.yml job asks.
  set(workflow_fixtures ${PROJECT_BINARY_DIR}/policy/workflow_cases)
  file(MAKE_DIRECTORY ${workflow_fixtures})
  file(READ ${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml workflow_ci)
  string(REPLACE "        if: github.event_name == 'pull_request'\n" "" workflow_ci "${workflow_ci}")
  file(READ ${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml workflow_ci_original)
  if(workflow_ci STREQUAL workflow_ci_original)
    message(FATAL_ERROR "policy.gate_base_copy.self_test: ci.yml holds no overlay guard to remove")
  endif()
  file(CONFIGURE OUTPUT ${workflow_fixtures}/ci-no-guard.yml CONTENT "${workflow_ci}" @ONLY NEWLINE_STYLE UNIX)
  set(gate_self ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
    -DCI=${workflow_fixtures}/ci-no-guard.yml -DCHECK=gate_base_copy
    -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" gate_self "${gate_self}")
  cogmaster_add_test(NAME policy.gate_base_copy.self_test
    COMMAND ${CMAKE_COMMAND} "-DCMD=${gate_self}" -DCODE=1
      "-DREGEX=gate_base_copy: the hygiene overlay runs only on a pull request"
      -P ${CMAKE_CURRENT_LIST_DIR}/../cmake/expect_fail.cmake
    LABELS hygiene policy TIMEOUT 30)

  # Fault prevented: the changes job's 3000-file cap sentinel being dropped or
  # inverted with no red test. The case drives the two real sentinel lines over a
  # 3001-line listing at the cap with CHANGED=3000; a rename over-counts lines, so
  # the count line passes and only the cap line can append the sentinel.
  file(READ ${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml gate_cap_ci)
  string(REPLACE "\n" ";" gate_cap_lines "${gate_cap_ci}")
  set(gate_cap_count "")
  set(gate_cap_cap "")
  foreach(line IN LISTS gate_cap_lines)
    if(gate_cap_count STREQUAL "" AND line MATCHES [=[wc -l < "\$RUNNER_TEMP/changed.txt"]=])
      set(gate_cap_count "${line}")
    endif()
    if(gate_cap_cap STREQUAL "" AND line MATCHES [=[-lt 3000]=])
      set(gate_cap_cap "${line}")
    endif()
  endforeach()
  if(gate_cap_count STREQUAL "" OR gate_cap_cap STREQUAL "")
    message(FATAL_ERROR "policy.gate_base_copy.cap: ci.yml is missing a sentinel line (wc -l or -lt 3000)")
  endif()
  file(CONFIGURE OUTPUT ${workflow_fixtures}/sentinel.sh
    CONTENT "${gate_cap_count}\n${gate_cap_cap}\n" @ONLY NEWLINE_STYLE UNIX)
  set(gate_cap_run [=[
set -u
sentinel=$1
run=$2
mkdir -p "$run"
seq 1 3001 > "$run/changed.txt"
RUNNER_TEMP="$run" CHANGED=3000 sh "$sentinel"
last=$(tail -n 1 "$run/changed.txt")
if [ "$last" != '(listing failed)' ]; then
  echo "policy.gate_base_copy.cap: last line is '$last', want '(listing failed)'"
  exit 1
fi
echo "policy.gate_base_copy.cap: the cap line appends the sentinel"
]=])
  cogmaster_add_test(NAME policy.gate_base_copy.cap
    COMMAND ${COGMASTER_SH} -c "${gate_cap_run}" sh
      ${workflow_fixtures}/sentinel.sh ${workflow_fixtures}/run
    LABELS hygiene policy TIMEOUT 30)

  file(WRITE ${workflow_fixtures}/comment-ci.yml [=[jobs:
  changes:
    permissions:  # least privilege; not a separator
      contents: read
      actions: write  # needed for the new step
]=])
  file(WRITE ${workflow_fixtures}/comment-release.yml [=[jobs:
  release-ci:
    permissions:
      contents: read
]=])
  set(perm_comment ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
    -DCI=${workflow_fixtures}/comment-ci.yml
    -DRELEASE=${workflow_fixtures}/comment-release.yml
    -DCHECK=permissions_union -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" perm_comment "${perm_comment}")
  cogmaster_add_test(NAME policy.permissions_union.comment
    COMMAND ${CMAKE_COMMAND} "-DCMD=${perm_comment}" -DCODE=1
      "-DREGEX=permissions_union: actions is missing from release-ci's permissions"
      -P ${CMAKE_CURRENT_LIST_DIR}/../cmake/expect_fail.cmake
    LABELS hygiene policy TIMEOUT 30)

  file(WRITE ${workflow_fixtures}/downgrade-ci.yml [=[jobs:
  changes:
    permissions:
      contents: write
]=])
  file(WRITE ${workflow_fixtures}/downgrade-release.yml [=[jobs:
  release-ci:
    permissions:
      contents: read
]=])
  set(perm_downgrade ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
    -DCI=${workflow_fixtures}/downgrade-ci.yml
    -DRELEASE=${workflow_fixtures}/downgrade-release.yml
    -DCHECK=permissions_union -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" perm_downgrade "${perm_downgrade}")
  cogmaster_add_test(NAME policy.permissions_union.downgrade
    COMMAND ${CMAKE_COMMAND} "-DCMD=${perm_downgrade}" -DCODE=1
      "-DREGEX=permissions_union: contents is read in release-ci but write in ci.yml"
      -P ${CMAKE_CURRENT_LIST_DIR}/../cmake/expect_fail.cmake
    LABELS hygiene policy TIMEOUT 30)
  return()
endif()

if(NOT DEFINED ROOT)
  message(FATAL_ERROR "workflow_cases: ROOT is not set")
endif()
if(NOT DEFINED CHECK)
  message(FATAL_ERROR "workflow_cases: CHECK is not set")
endif()
if(NOT DEFINED CI)
  set(CI "${ROOT}/.github/workflows/ci.yml")
endif()

if(CHECK STREQUAL "permissions_union")
  if(NOT DEFINED RELEASE)
    set(RELEASE "${ROOT}/.github/workflows/release.yml")
  endif()
  file(READ "${CI}" perm_ci)
  file(READ "${RELEASE}" perm_release)

  # Collect key:level entries from every `permissions:` block in a text. An
  # entry sits one indentation level below its `permissions:` line; a line at
  # or above that level ends the block. A `permission-*:` input under `with:`
  # is never a `permissions:` line, so it is not read.
  function(collect_permissions text out)
    string(REPLACE "\r" "" text "${text}")
    # A semicolon in a YAML value is data, not a list separator: escape it
    # before the newline split, so it stays inside its own line element.
    string(REPLACE ";" "\\;" text "${text}")
    string(REPLACE "\n" ";" lines "${text}")
    set(entries "")
    set(in_block FALSE)
    set(block_indent -1)
    foreach(line IN LISTS lines)
      # A trailing comment is not part of the entry: strip it before matching,
      # so `actions: write  # needed` and `permissions:  # least privilege`
      # are read rather than silently skipped.
      string(REGEX REPLACE "[ \t]+#.*$" "" line "${line}")
      if(line MATCHES "^( *)permissions:[ ]*$")
        set(in_block TRUE)
        string(LENGTH "${CMAKE_MATCH_1}" block_indent)
      elseif(in_block AND line MATCHES "^( *)([A-Za-z0-9_-]+):[ ]*([A-Za-z-]+)[ ]*$")
        string(LENGTH "${CMAKE_MATCH_1}" indent)
        if(indent GREATER block_indent)
          list(APPEND entries "${CMAKE_MATCH_2}:${CMAKE_MATCH_3}")
        else()
          set(in_block FALSE)
        endif()
      elseif(in_block AND line MATCHES "^[ ]*$")
        # A blank line inside the block does not end it.
      elseif(in_block)
        string(REGEX MATCH "^ *" leading "${line}")
        string(LENGTH "${leading}" indent)
        if(indent LESS_EQUAL block_indent)
          set(in_block FALSE)
        endif()
      endif()
    endforeach()
    set(${out} "${entries}" PARENT_SCOPE)
  endfunction()

  function(level_rank level out)
    if(level STREQUAL "write")
      set(${out} 2 PARENT_SCOPE)
    elseif(level STREQUAL "read")
      set(${out} 1 PARENT_SCOPE)
    else()
      set(${out} 0 PARENT_SCOPE)
    endif()
  endfunction()

  # The strongest level per key across ci.yml; write beats read.
  collect_permissions("${perm_ci}" ci_entries)
  set(union_keys "")
  foreach(entry IN LISTS ci_entries)
    string(REPLACE ":" ";" pair "${entry}")
    list(GET pair 0 key)
    list(GET pair 1 level)
    string(REPLACE "-" "_" vkey "${key}")
    level_rank("${level}" rank)
    if(NOT DEFINED "union_${vkey}")
      list(APPEND union_keys "${key}")
      set("union_${vkey}" "${rank}")
      set("union_${vkey}_level" "${level}")
    else()
      set(current "${union_${vkey}}")
      if(rank GREATER current)
        set("union_${vkey}" "${rank}")
        set("union_${vkey}_level" "${level}")
      endif()
    endif()
  endforeach()

  # An extra key models a new ci.yml job asking for a permission release-ci
  # does not grant; the negative control proves the assertion fails on it.
  if(DEFINED EXTRA AND NOT EXTRA STREQUAL "")
    string(REPLACE ":" ";" epair "${EXTRA}")
    list(GET epair 0 ekey)
    list(GET epair 1 elevel)
    string(REPLACE "-" "_" evkey "${ekey}")
    level_rank("${elevel}" erank)
    if(NOT DEFINED "union_${evkey}")
      list(APPEND union_keys "${ekey}")
      set("union_${evkey}" "${erank}")
      set("union_${evkey}_level" "${elevel}")
    else()
      set(current "${union_${evkey}}")
      if(erank GREATER current)
        set("union_${evkey}" "${erank}")
        set("union_${evkey}_level" "${elevel}")
      endif()
    endif()
  endif()

  # Bound the release-ci job so a permission elsewhere in release.yml cannot
  # satisfy the assertion.
  string(REPLACE "\n" ";" release_lines "${perm_release}")
  set(in_job FALSE)
  set(job_text "")
  foreach(line IN LISTS release_lines)
    if(line STREQUAL "  release-ci:")
      set(in_job TRUE)
    elseif(in_job AND line MATCHES "^  [A-Za-z0-9_-]+:[ ]*$")
      set(in_job FALSE)
    elseif(in_job)
      string(APPEND job_text "${line}\n")
    endif()
  endforeach()
  if(job_text STREQUAL "")
    message(FATAL_ERROR "permissions_union: release.yml has no release-ci job")
  endif()
  collect_permissions("${job_text}" release_entries)

  foreach(key IN LISTS union_keys)
    string(REPLACE "-" "_" vkey "${key}")
    level_rank("${union_${vkey}_level}" urank)
    set(found FALSE)
    foreach(entry IN LISTS release_entries)
      string(REPLACE ":" ";" rpair "${entry}")
      list(GET rpair 0 rkey)
      if(rkey STREQUAL key)
        list(GET rpair 1 rlevel)
        level_rank("${rlevel}" rrank)
        set(found TRUE)
        if(rrank LESS urank)
          message(FATAL_ERROR "permissions_union: ${key} is ${rlevel} in release-ci but ${union_${vkey}_level} in ci.yml")
        endif()
      endif()
    endforeach()
    if(NOT found)
      message(FATAL_ERROR "permissions_union: ${key} is missing from release-ci's permissions")
    endif()
    message(STATUS "permissions_union: ${key} ${union_${vkey}_level}")
  endforeach()
  return()
endif()

if(NOT CHECK STREQUAL "gate_base_copy")
  message(FATAL_ERROR "workflow_cases: unknown CHECK '${CHECK}'")
endif()
file(READ "${CI}" ci)

# One line per assertion; FATAL_ERROR names the one that is missing.
function(assert_gt actual bound description)
  if(NOT (${actual} GREATER ${bound}))
    message(FATAL_ERROR "gate_base_copy: ${description}")
  endif()
  message(STATUS "gate_base_copy: ${description}")
endfunction()
function(assert_eq actual expected description)
  if(NOT (${actual} EQUAL ${expected}))
    message(FATAL_ERROR "gate_base_copy: ${description}")
  endif()
  message(STATUS "gate_base_copy: ${description}")
endfunction()

# Bound each job so a string elsewhere in the workflow cannot satisfy a check.
string(FIND "${ci}" "\n  changes:" changes_start)
if(changes_start EQUAL -1)
  message(FATAL_ERROR "gate_base_copy: ci.yml has no changes job")
endif()
string(FIND "${ci}" "\n  hygiene:" hygiene_start)
if(hygiene_start EQUAL -1 OR hygiene_start LESS changes_start)
  message(FATAL_ERROR "gate_base_copy: ci.yml has no hygiene job after changes")
endif()
string(FIND "${ci}" "run: cmake --workflow --preset hygiene" hygiene_preset)
if(hygiene_preset EQUAL -1 OR hygiene_preset LESS hygiene_start)
  message(FATAL_ERROR "gate_base_copy: ci.yml's hygiene job has no preset run")
endif()
math(EXPR changes_length "${hygiene_start} - ${changes_start}")
string(SUBSTRING "${ci}" ${changes_start} ${changes_length} changes_block)
math(EXPR hygiene_length "${hygiene_preset} - ${hygiene_start}")
string(SUBSTRING "${ci}" ${hygiene_start} ${hygiene_length} hygiene_block)

# Both checkouts fetch the base history, so git show can reach base.sha.
string(FIND "${changes_block}" "fetch-depth: 0" changes_fetch)
assert_gt("${changes_fetch}" -1 "the changes checkout fetches full history")
string(FIND "${hygiene_block}" "fetch-depth: 0" hygiene_fetch)
assert_gt("${hygiene_fetch}" -1 "the hygiene checkout fetches full history")

# The changes job runs base copies of both scripts, after its non-pull-request
# early return, so a push, schedule or dispatch never reads a base sha.
string(FIND "${changes_block}" [=[if [ -z "$NUMBER" ]]=] early_return)
assert_gt("${early_return}" -1 "the changes job keeps its non-pull-request early return")
string(FIND "${changes_block}" [=[git show "$BASE_SHA:scripts/classify-changes.sh"]=] classify_show)
assert_gt("${classify_show}" -1 "the changes job extracts the classifier from the base commit")
assert_gt("${classify_show}" "${early_return}" "the changes classifier copy comes after the early return")
string(FIND "${changes_block}" [=[git show "$BASE_SHA:scripts/check-title.sh"]=] title_show)
assert_gt("${title_show}" -1 "the changes job extracts the title check from the base commit")
assert_gt("${title_show}" "${early_return}" "the changes title copy comes after the early return")

# A listing cut short of the API's changed-file count is unreadable too: the
# job appends the sentinel the title check fails closed on, after the listing
# write, so a source path past the cut still needs a releasing title. The
# operator and its operand are pinned as well as the presence and order: an
# edit to -gt, -le or a constant satisfies those while changing which listings
# are cut.
string(FIND "${changes_block}" [=[wc -l < "$RUNNER_TEMP/changed.txt"]=] short_listing_count)
assert_gt("${short_listing_count}" -1 "the changes job counts the listing lines (short listing)")
string(FIND "${changes_block}" [=[|| echo '(listing failed)' >> "$RUNNER_TEMP/changed.txt"]=] short_listing_sentinel)
assert_gt("${short_listing_sentinel}" -1 "the changes job appends the sentinel to a short listing")
string(FIND "${changes_block}" [=[> "$RUNNER_TEMP/changed.txt"]=] listing_write)
assert_gt("${short_listing_count}" "${listing_write}" "the short listing check follows the listing write")
string(FIND "${changes_block}" [=[-ge "$CHANGED"]=] short_listing_compare)
assert_gt("${short_listing_compare}" -1 "the short listing compares the line count with -ge against the changed-file count")
assert_gt("${short_listing_compare}" "${listing_write}" "the -ge comparison follows the listing write")

# Fails closed: no fallback to the head copy.
string(FIND "${ci}" "gate: no base sha on a pull request" no_base)
assert_gt("${no_base}" -1 "a missing base sha fails closed with a gate: message")
string(FIND "${ci}" "gate: cannot read" cannot_read)
assert_gt("${cannot_read}" -1 "an unreadable gate file fails closed with a gate: message")

# The hygiene job overlays the base preset, script and check programs.
string(FIND "${hygiene_block}" [=[git show "$BASE_SHA:CMakePresets.json"]=] presets_show)
assert_gt("${presets_show}" -1 "the hygiene overlay extracts CMakePresets.json from the base commit")
string(FIND "${hygiene_block}" [=[git show "$BASE_SHA:scripts/hygiene.sh"]=] hygiene_show)
assert_gt("${hygiene_show}" -1 "the hygiene overlay extracts scripts/hygiene.sh from the base commit")
string(FIND "${hygiene_block}" [=[git ls-tree -r --name-only "$BASE_SHA" -- tests/cmake]=] ls_tree)
assert_gt("${ls_tree}" -1 "the hygiene overlay enumerates the base tests/cmake programs")

# The overlay runs only on a pull request, before the preset.
string(FIND "${hygiene_block}" "if: github.event_name == 'pull_request'" pr_guard)
assert_gt("${pr_guard}" -1 "the hygiene overlay runs only on a pull request")
assert_gt("${ls_tree}" "${pr_guard}" "the hygiene overlay guard precedes its body")

# The hygiene lane's own tests stay head data, so the overlay names neither
# script the head fixtures exercise.
string(FIND "${hygiene_block}" "scripts/classify-changes.sh" hygiene_names_classify)
assert_eq("${hygiene_names_classify}" -1 "the hygiene overlay does not name the classifier")
string(FIND "${hygiene_block}" "scripts/check-title.sh" hygiene_names_title)
assert_eq("${hygiene_names_title}" -1 "the hygiene overlay does not name the title check")

# The hygiene lane's own tests stay head data: the overlay copies the base
# programs but never tests/hygiene, so a pull request's new test runs against
# the base program (a two-step land, documented in maintaining.md).
string(FIND "${hygiene_block}" "tests/hygiene/" hygiene_names_tests)
assert_eq("${hygiene_names_tests}" -1 "the hygiene overlay leaves the head tests in place")
