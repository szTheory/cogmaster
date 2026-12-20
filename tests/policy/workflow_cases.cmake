# Asserts that ci.yml's changes and hygiene jobs run base-commit copies of
# their gate programs and fail closed when the base is unreadable. Fault
# prevented: a pull request that edits a gate is judged by its own head copy.
#
# Dual mode: included at configure time it registers the test; run with
# `cmake -DROOT=... [-DCI=...] -DCHECK=gate_base_copy -P` it performs the
# assertions, so the same file is both the registration and the check.
if(COMMAND cogmaster_add_test)
  cogmaster_add_test(NAME policy.gate_base_copy
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
      -DCI=${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml -DCHECK=gate_base_copy
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS hygiene policy TIMEOUT 30)
  return()
endif()

if(NOT DEFINED ROOT)
  message(FATAL_ERROR "workflow_cases: ROOT is not set")
endif()
if(NOT DEFINED CHECK OR NOT CHECK STREQUAL "gate_base_copy")
  message(FATAL_ERROR "workflow_cases: unknown CHECK '${CHECK}'")
endif()
if(NOT DEFINED CI)
  set(CI "${ROOT}/.github/workflows/ci.yml")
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
