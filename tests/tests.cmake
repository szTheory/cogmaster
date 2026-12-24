# Every subsystem's tests. Each file is include()d, never add_subdirectory()d,
# so the top-level directory's TESTS property holds every name and the
# inventory check in cmake/CogmasterTests.cmake sees them all. The hygiene lane
# registers only its own tests, the nofp lane only the abi tests, the fuzz
# lane only the libFuzzer runs and the vectors-full lane only the full shards.
if(COGMASTER_LIBRARY)
  find_program(library_sh sh REQUIRED)
  add_test(NAME library.local COMMAND ${CMAKE_COMMAND} -E env
    "COGMASTER_LIBRARY_RUN=$<TARGET_FILE:cogmaster-run>" "COGMASTER_LIBRARY_EMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
    ${library_sh} ${PROJECT_SOURCE_DIR}/scripts/library.sh run)
  set_tests_properties(library.local PROPERTIES LABELS local)
  # Fault prevented: a window of a dump in the owner's directory reaching the tree or a build output. Runs the script
  # with no argument so it reads the directory itself; with none configured it passes and says 0 compared.
  # Timeout: 300 s; a local run reads the tree and the build outputs through od and awk.
  add_test(NAME local.firmware_window_scan COMMAND ${library_sh} ${PROJECT_SOURCE_DIR}/scripts/firmware-window.sh)
  set_tests_properties(local.firmware_window_scan PROPERTIES LABELS local TIMEOUT 300)
  return()
endif()
if(COGMASTER_HYGIENE)
  include(${CMAKE_CURRENT_LIST_DIR}/hygiene/tests.cmake)
  return()
endif()
if(COGMASTER_NOFP)
  include(${CMAKE_CURRENT_LIST_DIR}/abi/tests.cmake)
  return()
endif()
if(COGMASTER_LIBFUZZER)
  include(${CMAKE_CURRENT_LIST_DIR}/fuzz/tests.cmake)
  return()
endif()
if(COGMASTER_VECTORS_FULL)
  include(${CMAKE_CURRENT_LIST_DIR}/z80/tests.cmake)
  return()
endif()
include(${CMAKE_CURRENT_LIST_DIR}/testcard_pins.cmake)
# One frame count for the two-entry Megacart menu's runner pin and its
# in-process host parity leg, so the input scripts and both digests agree.
set(COGMASTER_MEGACART_MENU_FRAMES 10)
# One frame count for the 188-in-1 menu's runner pin, so the input scripts and the
# digest agree.
set(COGMASTER_KOREAN_188_MENU_FRAMES 10)
include(${CMAKE_CURRENT_LIST_DIR}/abi/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/core/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/bus/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/vdp/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/io/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/ports/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/bios/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/audio/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/mapper/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/cart/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/z80/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/host/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/install/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/fuzz/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/runner/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/perf/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/mame/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/policy/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/compat/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/library/tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/release/tests.cmake)
# After the hygiene and nofp returns, so those lanes never download WLA-DX.
if(COGMASTER_FIXTURES)
  include(${PROJECT_SOURCE_DIR}/cmake/WlaDx.cmake)
  include(${CMAKE_CURRENT_LIST_DIR}/fixtures/tests.cmake)
endif()
if(COGMASTER_BUILD_LIBRETRO)
  include(${CMAKE_CURRENT_LIST_DIR}/libretro/tests.cmake)
endif()
# Fault prevented: a truncated pull-request file listing read as a complete one, so a source change skips its heavy
# jobs. The driver executes the two real sentinel lines out of ci.yml over written listings and asserts the
# classifier's own heavy=/release_inputs= verdict; the negative controls below prove it cannot pass with either
# sentinel line removed. The `portable` label is required: the be32 and wasm32 test presets filter on ^portable$.
# Timeout: 60 s floor; new test, no runs yet.
find_program(changes_cap_sh sh REQUIRED)
set(changes_cap_dir ${CMAKE_BINARY_DIR}/policy/changes_cap)
file(MAKE_DIRECTORY ${changes_cap_dir})
set(changes_cap_run [=[
set -u
classifier=$2
work=$3
mkdir -p "$work"
short=$(grep -F 'wc -l' "$1")
cap=$(grep -F -- '-lt 3000' "$1")
if [ -z "$short" ]; then
  echo 'policy.changes_cap: ci.yml has no short-listing line'
  exit 1
fi
if [ -z "$cap" ]; then
  echo 'policy.changes_cap: ci.yml has no cap line'
  exit 1
fi
printf '%s\n%s\n' "$short" "$cap" > "$work/sentinel.sh"
failed=false
run_case() {
  name=$1
  want_heavy=$2
  want_release=$3
  lines=$4
  changed=$5
  awk -v n="$lines" 'BEGIN { for (i = 1; i <= n; i++) print ".planning/f" i ".md" }' > "$work/changed.txt"
  RUNNER_TEMP="$work" CHANGED="$changed" sh "$work/sentinel.sh"
  got=$(sh "$classifier" "$changed" < "$work/changed.txt" | tr '\n' ' ')
  if [ "$got" != "heavy=$want_heavy release_inputs=$want_release " ]; then
    echo "policy.changes_cap: $name want heavy=$want_heavy release_inputs=$want_release, got $got"
    failed=true
  fi
}
# Each listing earns its place: complete fails when -ge becomes -gt (3 is not
# greater than 3, so a sentinel is appended); rename fails when -ge becomes -eq
# (a rename's two lines are not equal to the one changed file); short fails
# when the count comparison is dropped or loosened; cap_under fails when the cap
# constant drops below 3000; cap_at fails when -lt becomes -le. Every listing
# holds .planning/ paths only, so an unsentineled listing is always false/false.
run_case short true unknown 1 3
run_case complete false false 3 3
run_case rename false false 2 1
run_case cap_under false false 2999 2999
run_case cap_at true unknown 3000 3000
echo "policy.changes_cap: 5 listings"
[ "$failed" = false ] || exit 1
]=])
file(CONFIGURE OUTPUT ${changes_cap_dir}/run.sh CONTENT "${changes_cap_run}" @ONLY NEWLINE_STYLE UNIX)
cogmaster_add_test(NAME policy.changes_cap
  COMMAND ${changes_cap_sh} ${changes_cap_dir}/run.sh ${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml
    ${PROJECT_SOURCE_DIR}/scripts/classify-changes.sh ${changes_cap_dir}
  LABELS portable policy TIMEOUT 60)
# Fault prevented: a reworded or dropped sentinel line letting the driver pass vacuously, so the behavioural test
# proves nothing. Each control removes one whole sentinel line from a copy of ci.yml, asserts the copy changed, and
# requires the driver to refuse by name. file(WRITE) is used, never file(CONFIGURE), because @ONLY would substitute
# @ sequences inside the workflow. -DCODE=1 is the driver's own failure status, so a control asserts the refusal
# rather than a crash.
file(READ ${PROJECT_SOURCE_DIR}/.github/workflows/ci.yml changes_cap_ci)
string(REGEX REPLACE "\n[^\n]*-lt 3000[^\n]*" "" changes_cap_ci_no_cap "${changes_cap_ci}")
if(changes_cap_ci_no_cap STREQUAL changes_cap_ci)
  message(FATAL_ERROR "policy.changes_cap.control.cap: ci.yml holds no cap line to remove")
endif()
file(WRITE ${changes_cap_dir}/ci-no-cap.yml "${changes_cap_ci_no_cap}")
string(REGEX REPLACE "\n[^\n]*wc -l[^\n]*" "" changes_cap_ci_no_count "${changes_cap_ci}")
if(changes_cap_ci_no_count STREQUAL changes_cap_ci)
  message(FATAL_ERROR "policy.changes_cap.control.count: ci.yml holds no short-listing line to remove")
endif()
file(WRITE ${changes_cap_dir}/ci-no-count.yml "${changes_cap_ci_no_count}")
set(changes_cap_control_cap ${changes_cap_sh} ${changes_cap_dir}/run.sh
  ${changes_cap_dir}/ci-no-cap.yml ${PROJECT_SOURCE_DIR}/scripts/classify-changes.sh
  ${changes_cap_dir}/control-cap)
string(REPLACE ";" "$<SEMICOLON>" changes_cap_control_cap "${changes_cap_control_cap}")
cogmaster_add_test(NAME policy.changes_cap.control.cap
  COMMAND ${CMAKE_COMMAND} "-DCMD=${changes_cap_control_cap}" -DCODE=1
    "-DREGEX=policy.changes_cap: ci.yml has no cap line"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS portable policy TIMEOUT 60)
set(changes_cap_control_count ${changes_cap_sh} ${changes_cap_dir}/run.sh
  ${changes_cap_dir}/ci-no-count.yml ${PROJECT_SOURCE_DIR}/scripts/classify-changes.sh
  ${changes_cap_dir}/control-count)
string(REPLACE ";" "$<SEMICOLON>" changes_cap_control_count "${changes_cap_control_count}")
cogmaster_add_test(NAME policy.changes_cap.control.count
  COMMAND ${CMAKE_COMMAND} "-DCMD=${changes_cap_control_count}" -DCODE=1
    "-DREGEX=policy.changes_cap: ci.yml has no short-listing line"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS portable policy TIMEOUT 60)
