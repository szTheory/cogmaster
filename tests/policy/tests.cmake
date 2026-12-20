# Repository policy tests: rules about the tests, the documents and the
# notices themselves.
set(policy_scripts ${CMAKE_CURRENT_LIST_DIR}/../cmake)

cogmaster_add_test(NAME policy.no_skip
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCHECK=no_skip -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 10)

# The self test scans a tree holding one forbidden line and expects that line
# named. The property name is built in pieces so policy.no_skip passes here.
set(policy_rule SKIP_)
string(APPEND policy_rule RETURN_CODE)
set(policy_fixture ${PROJECT_BINARY_DIR}/policy/no_skip_fixture)
file(WRITE ${policy_fixture}/CMakeLists.txt
  "set_tests_properties(t PROPERTIES ${policy_rule} 77)\n")
set(policy_cmd ${CMAKE_COMMAND} -DROOT=${policy_fixture} -DCHECK=no_skip -P ${policy_scripts}/repository.cmake)
string(REPLACE ";" "$<SEMICOLON>" policy_cmd "${policy_cmd}")
cogmaster_add_test(NAME policy.no_skip.self_test
  COMMAND ${CMAKE_COMMAND} "-DCMD=${policy_cmd}" -DCODE=1
    "-DREGEX=CMakeLists.txt:1: ${policy_rule}" -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 10)

# One version source. The tree is checked at the current version and at the
# next minor and next patch, the versions a release pull request writes into
# version.txt; the self test is a fixture repository holding its version in
# a second tracked file and expects that file named.
cogmaster_add_test(NAME release.single_version_source
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCHECK=single_version -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 30)
cogmaster_add_test(NAME release.single_version_source.next
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DNEXT=ON
    -DCHECK=single_version -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 30)

find_package(Git REQUIRED)
set(policy_repo ${PROJECT_BINARY_DIR}/policy/version_fixture)
file(REMOVE_RECURSE ${policy_repo})
file(WRITE ${policy_repo}/version.txt "1.2.3\n")
file(WRITE ${policy_repo}/notes.md "Released as 1.2.3 today.\n")
execute_process(COMMAND ${GIT_EXECUTABLE} init -q WORKING_DIRECTORY ${policy_repo}
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${GIT_EXECUTABLE} add version.txt notes.md
  WORKING_DIRECTORY ${policy_repo} COMMAND_ERROR_IS_FATAL ANY)
set(policy_cmd ${CMAKE_COMMAND} -DROOT=${policy_repo} -DCHECK=single_version -P ${policy_scripts}/repository.cmake)
string(REPLACE ";" "$<SEMICOLON>" policy_cmd "${policy_cmd}")
cogmaster_add_test(NAME release.single_version_source.self_test
  COMMAND ${CMAKE_COMMAND} "-DCMD=${policy_cmd}" -DCODE=1
    "-DREGEX=notes.md holds 1.2.3" -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 30)

# Fault prevented: a copy of the unlicensed FluBBa archive or its ROM member
# entering the tracked tree, and a scan that saw nothing. The control is a
# throwaway repository holding one file whose own digest is passed as the
# archive digest, so the scan must name that file and fail.
cogmaster_add_test(NAME policy.flubba_absent
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}
    -DZIP_DIGEST=6b8f113e54c084d542ae2f87951451724b4dfa85eae95f3b9a5121e6b1bd1179
    -DROM_DIGEST=2b64b55ded7406aecf60a85547639dd4a0ab9f9c212a04676b79e15e8711f3a0
    -P ${policy_scripts}/flubba_scan.cmake
  LABELS policy TIMEOUT 30)
set(flubba_repo ${PROJECT_BINARY_DIR}/policy/flubba_fixture)
file(REMOVE_RECURSE ${flubba_repo})
file(MAKE_DIRECTORY ${flubba_repo})
file(WRITE ${flubba_repo}/copy.bin "owned control bytes for the FluBBa scan\n")
execute_process(COMMAND ${GIT_EXECUTABLE} init -q WORKING_DIRECTORY ${flubba_repo}
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${GIT_EXECUTABLE} add copy.bin WORKING_DIRECTORY ${flubba_repo}
  COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 ${flubba_repo}/copy.bin flubba_copy_digest)
set(flubba_cmd ${CMAKE_COMMAND} -DROOT=${flubba_repo} -DZIP_DIGEST=${flubba_copy_digest}
  -DROM_DIGEST=2b64b55ded7406aecf60a85547639dd4a0ab9f9c212a04676b79e15e8711f3a0
  -P ${policy_scripts}/flubba_scan.cmake)
string(REPLACE ";" "$<SEMICOLON>" flubba_cmd "${flubba_cmd}")
cogmaster_add_test(NAME policy.flubba_absent.self_test
  COMMAND ${CMAKE_COMMAND} "-DCMD=${flubba_cmd}" -DCODE=1
    "-DREGEX=copy\\.bin: digest of the FluBBa archive or ROM"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 30)

# The scan reads the NUL-delimited list, so a tracked name holding ';' cannot
# hide: 400 filler files let the vulnerable scan pass its vacuous guard, and
# the planted copy named evil;name.bin must still be named and refused.
set(flubba_semi_repo ${PROJECT_BINARY_DIR}/policy/flubba_semicolon_fixture)
file(REMOVE_RECURSE ${flubba_semi_repo})
file(MAKE_DIRECTORY ${flubba_semi_repo})
foreach(filler RANGE 1 400)
  file(WRITE ${flubba_semi_repo}/filler_${filler}.txt "filler\n")
endforeach()
file(WRITE "${flubba_semi_repo}/evil;name.bin" "owned control bytes for the FluBBa scan\n")
execute_process(COMMAND ${GIT_EXECUTABLE} init -q WORKING_DIRECTORY ${flubba_semi_repo}
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${GIT_EXECUTABLE} add . WORKING_DIRECTORY ${flubba_semi_repo}
  COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${flubba_semi_repo}/evil;name.bin" flubba_semi_digest)
set(flubba_semi_cmd ${CMAKE_COMMAND} -DROOT=${flubba_semi_repo} -DZIP_DIGEST=${flubba_semi_digest}
  -DROM_DIGEST=2b64b55ded7406aecf60a85547639dd4a0ab9f9c212a04676b79e15e8711f3a0
  -P ${policy_scripts}/flubba_scan.cmake)
string(REPLACE ";" "$<SEMICOLON>" flubba_semi_cmd "${flubba_semi_cmd}")
cogmaster_add_test(NAME policy.flubba_absent.semicolon
  COMMAND ${CMAKE_COMMAND} "-DCMD=${flubba_semi_cmd}" -DCODE=1
    "-DREGEX=name\\.bin: digest of the FluBBa archive or ROM"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 30)

cogmaster_add_test(NAME docs.budgets
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -P ${policy_scripts}/budgets.cmake
  LABELS policy TIMEOUT 10)

# Fault prevented: a session template whose CRC-16 was copied from a run or never
# checked, so a transcription error passes as a hardware capture. The controls
# change one value and remove one row; each must fail naming its block.
cogmaster_add_test(NAME policy.session_csv
  COMMAND ${CMAKE_COMMAND} -DCSV=${PROJECT_SOURCE_DIR}/tests/hw/2026-12-19/session.csv
    -P ${policy_scripts}/session_csv.cmake
  LABELS policy TIMEOUT 10)
set(session_dir ${PROJECT_BINARY_DIR}/policy/session_csv)
file(REMOVE_RECURSE ${session_dir})
file(READ ${PROJECT_SOURCE_DIR}/tests/hw/2026-12-19/session.csv session_rows)
string(REGEX REPLACE "(\nsms2,[^,]*,00,)[0-9A-F]+," "\\1FFFF," session_wrong "${session_rows}")
if(session_wrong STREQUAL session_rows)
  message(FATAL_ERROR "policy.session_csv.wrong_crc: the value change did not apply")
endif()
file(WRITE ${session_dir}/wrong_crc.csv "${session_wrong}")
string(REGEX REPLACE "\ngg,[^,]*,0A,[^\n]*\n" "\n" session_missing "${session_rows}")
if(session_missing STREQUAL session_rows)
  message(FATAL_ERROR "policy.session_csv.missing_row: the row removal did not apply")
endif()
file(WRITE ${session_dir}/missing_row.csv "${session_missing}")
set(session_wrong_cmd ${CMAKE_COMMAND} -DCSV=${session_dir}/wrong_crc.csv
  -P ${policy_scripts}/session_csv.cmake)
string(REPLACE ";" "$<SEMICOLON>" session_wrong_cmd "${session_wrong_cmd}")
cogmaster_add_test(NAME policy.session_csv.wrong_crc
  COMMAND ${CMAKE_COMMAND} "-DCMD=${session_wrong_cmd}" -DCODE=1
    "-DREGEX=sms2 vdp_timing_sms2\\.sms: crc [0-9A-F]+ is not the computed"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 10)
set(session_missing_cmd ${CMAKE_COMMAND} -DCSV=${session_dir}/missing_row.csv
  -P ${policy_scripts}/session_csv.cmake)
string(REPLACE ";" "$<SEMICOLON>" session_missing_cmd "${session_missing_cmd}")
cogmaster_add_test(NAME policy.session_csv.missing_row
  COMMAND ${CMAKE_COMMAND} "-DCMD=${session_missing_cmd}" -DCODE=1
    "-DREGEX=gg vdp_timing_gg\\.gg: missing record 0A"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 10)
# A duplicated non-adjacent block: the sms1 rows again after the last block. The
# runner keys blocks by console and rom across the file, so the policy check must
# refuse an interleaved key rather than accept it as a second block.
set(session_sms1_rows "")
string(REPLACE "\n" ";" session_lines "${session_rows}")
foreach(line IN LISTS session_lines)
  if(line MATCHES "^sms1,")
    string(APPEND session_sms1_rows "${line}\n")
  endif()
endforeach()
if(session_sms1_rows STREQUAL "")
  message(FATAL_ERROR "policy.session_csv.interleaved: the shipped session.csv no longer holds an sms1 block")
endif()
set(session_interleaved "${session_rows}${session_sms1_rows}")
if(session_interleaved STREQUAL session_rows)
  message(FATAL_ERROR "policy.session_csv.interleaved: the append did not apply")
endif()
file(WRITE ${session_dir}/interleaved.csv "${session_interleaved}")
set(session_interleaved_cmd ${CMAKE_COMMAND} -DCSV=${session_dir}/interleaved.csv
  -P ${policy_scripts}/session_csv.cmake)
string(REPLACE ";" "$<SEMICOLON>" session_interleaved_cmd "${session_interleaved_cmd}")
cogmaster_add_test(NAME policy.session_csv.interleaved
  COMMAND ${CMAKE_COMMAND} "-DCMD=${session_interleaved_cmd}" -DCODE=1
    "-DREGEX=sms1 .*: block is interleaved"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 10)

include(${CMAKE_CURRENT_LIST_DIR}/budget_cases.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/cheat_strings_cases.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/firmware_release_cases.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/tooling_cases.cmake)

# quality.json holds the ceilings and floors; the real file is checked against
# the two inventories' line counts. Each control is a fixture limit one step
# past the measured value, an absent key or a malformed file, and expects the
# key or the file named.
cogmaster_add_test(NAME policy.quality
  COMMAND ${CMAKE_COMMAND} -DQUALITY=${PROJECT_SOURCE_DIR}/quality.json
    "-DMEASURED=tests.ci=lines:${PROJECT_SOURCE_DIR}/tests/inventory/ci.txt$<SEMICOLON>tests.wasm32=lines:${PROJECT_SOURCE_DIR}/tests/inventory/wasm32.txt"
    -P ${policy_scripts}/quality.cmake
  LABELS policy TIMEOUT 10)
set(quality_dir ${PROJECT_BINARY_DIR}/policy/quality)
file(REMOVE_RECURSE ${quality_dir})
file(WRITE ${quality_dir}/three.txt "# header\na\nb\nc\n")
function(quality_control name json measured regex)
  file(WRITE ${quality_dir}/${name}.json "${json}")
  set(command ${CMAKE_COMMAND} -DQUALITY=${quality_dir}/${name}.json "-DMEASURED=${measured}"
    -P ${policy_scripts}/quality.cmake)
  string(REPLACE ";" "$<SEMICOLON>" command "${command}")
  cogmaster_add_test(NAME policy.quality.${name}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${command}" -DCODE=1 "-DREGEX=${regex}" -P ${policy_scripts}/expect_fail.cmake
    LABELS policy TIMEOUT 10)
endfunction()
quality_control(ceiling "{\"ceilings\": {\"size.fixture\": 14}}\n"
  "size.fixture=bytes:${quality_dir}/three.txt" "quality:[ \n]+size\\.fixture")
quality_control(floor "{\"floors\": {\"tests.fixture\": 4}}\n"
  "tests.fixture=lines:${quality_dir}/three.txt" "quality:[ \n]+tests\\.fixture")
quality_control(missing_key "{\"ceilings\": {}, \"floors\": {}}\n"
  "tests.absent=lines:${quality_dir}/three.txt" "quality:[ \n]+tests\\.absent.*3")
quality_control(malformed "{\"ceilings\": "
  "tests.fixture=lines:${quality_dir}/three.txt" "malformed\\.json[ \n]+is[ \n]+not[ \n]+valid")
quality_control(floor_null "{\"floors\": {\"tests.fixture\": null}}\n"
  "tests.fixture=lines:${quality_dir}/three.txt" "quality:[ \n]+floor[ \n]+tests\\.fixture:[ \n]+.*is[ \n]+not[ \n]+a[ \n]+non-negative[ \n]+integer")

# The ratchet compares the file with the one on the base branch: a limit that
# loosens needs a reasons entry for its key that the base does not already
# hold. Each control writes a head and a base fixture; an absent base passes.
function(quality_ratchet name code head base regex)
  file(WRITE ${quality_dir}/${name}.json "${head}")
  if(base STREQUAL "ABSENT")
    set(base_file ${quality_dir}/${name}.absent.json)
  else()
    set(base_file ${quality_dir}/${name}.base.json)
    file(WRITE ${base_file} "${base}")
  endif()
  set(command ${CMAKE_COMMAND} -DQUALITY=${quality_dir}/${name}.json -DBASE=${base_file}
    "-DMEASURED=tests.fixture=lines:${quality_dir}/three.txt" -P ${policy_scripts}/quality.cmake)
  if(code EQUAL 0)
    cogmaster_add_test(NAME policy.quality.${name} COMMAND ${command} LABELS policy TIMEOUT 10)
    set_tests_properties(policy.quality.${name} PROPERTIES PASS_REGULAR_EXPRESSION "${regex}")
  else()
    string(REPLACE ";" "$<SEMICOLON>" command "${command}")
    cogmaster_add_test(NAME policy.quality.${name}
      COMMAND ${CMAKE_COMMAND} "-DCMD=${command}" -DCODE=1 "-DREGEX=${regex}" -P ${policy_scripts}/expect_fail.cmake
      LABELS policy TIMEOUT 10)
  endif()
endfunction()
set(quality_4 "{\"ceilings\": {\"tests.fixture\": 4}}\n")
set(quality_5 "{\"ceilings\": {\"tests.fixture\": 5}}\n")
set(quality_4_grew "{\"ceilings\": {\"tests.fixture\": 4}, \"reasons\": [{\"key\": \"tests.fixture\", \"reason\": \"grew\"}]}\n")
set(quality_5_grew "{\"ceilings\": {\"tests.fixture\": 5}, \"reasons\": [{\"key\": \"tests.fixture\", \"reason\": \"grew\"}]}\n")
quality_ratchet(base_absent 0 "${quality_5}" ABSENT "quality: no base file")
quality_ratchet(tightened 0 "${quality_4}" "${quality_5}" "tests\\.fixture measured=3")
quality_ratchet(new_reason 0 "${quality_5_grew}" "${quality_4}" "tests\\.fixture measured=3")
quality_ratchet(loosened 1 "${quality_5}" "${quality_4}"
  "quality:[ \n]+tests\\.fixture:[ \n]+loosened[ \n]+from[ \n]+4[ \n]+to[ \n]+5")
quality_ratchet(reused_reason 1 "${quality_5_grew}" "${quality_4_grew}" "quality:[ \n]+tests\\.fixture")
quality_ratchet(base_null 1 "${quality_5}" "{\"ceilings\": {\"tests.fixture\": null}}\n"
  "quality:[ \n]+ceiling[ \n]+tests\\.fixture:[ \n]+.*is[ \n]+not[ \n]+a[ \n]+non-negative[ \n]+integer")

# A value that is not a non-negative integer must fail the gate, as both a
# ceiling and a floor: a null or empty limit compares as zero, so without the
# check the limit silently disappears. The null floor is already registered
# above, so the loop covers the other thirteen combinations.
function(quality_value_control section type value)
  if(section STREQUAL "ceilings")
    set(kind ceiling)
  else()
    set(kind floor)
  endif()
  set(json "{\"${section}\": {\"tests.fixture\": ${value}}}\n")
  quality_control(${kind}_${type} "${json}"
    "tests.fixture=lines:${quality_dir}/three.txt"
    "quality:[ \n]+${kind}[ \n]+tests\\.fixture:[ \n]+.*is[ \n]+not[ \n]+a[ \n]+non-negative[ \n]+integer")
endfunction()
quality_value_control(ceilings null null)
quality_value_control(ceilings empty "\"\"")
quality_value_control(ceilings abc "\"abc\"")
quality_value_control(ceilings float "1.5")
quality_value_control(ceilings true "true")
quality_value_control(ceilings array "[]")
quality_value_control(ceilings object "{}")
quality_value_control(floors empty "\"\"")
quality_value_control(floors abc "\"abc\"")
quality_value_control(floors float "1.5")
quality_value_control(floors true "true")
quality_value_control(floors array "[]")
quality_value_control(floors object "{}")

# A valid integer still passes, so a validator that rejects every value fails.
function(quality_ok name json regex)
  file(WRITE ${quality_dir}/${name}.json "${json}")
  set(command ${CMAKE_COMMAND} -DQUALITY=${quality_dir}/${name}.json
    "-DMEASURED=tests.fixture=lines:${quality_dir}/three.txt" -P ${policy_scripts}/quality.cmake)
  cogmaster_add_test(NAME policy.quality.${name} COMMAND ${command} LABELS policy TIMEOUT 10)
  set_tests_properties(policy.quality.${name} PROPERTIES PASS_REGULAR_EXPRESSION "${regex}")
endfunction()
quality_ok(valid_ceiling "{\"ceilings\": {\"tests.fixture\": 3}}\n" "tests\\.fixture measured=3 ceiling=3")
quality_ok(valid_floor "{\"floors\": {\"tests.fixture\": 3}}\n" "tests\\.fixture measured=3 floor=3")

# Every public name in the header appears in the embedding guide, and the
# guide names nothing the header, the version header or the build lacks. The
# self test is a header declaring a call its guide omits beside a guide naming
# a call its header lacks, and expects both named.
cogmaster_add_test(NAME docs.api_names
  COMMAND ${CMAKE_COMMAND} -DHEADER=${PROJECT_SOURCE_DIR}/include/cogmaster.h
    "-DDOC=${PROJECT_SOURCE_DIR}/docs/embedding.md$<SEMICOLON>${PROJECT_SOURCE_DIR}/docs/saves.md$<SEMICOLON>${PROJECT_SOURCE_DIR}/docs/boards.md$<SEMICOLON>${PROJECT_SOURCE_DIR}/docs/states.md"
    "-DOTHER=${PROJECT_SOURCE_DIR}/cmake/version.h.in$<SEMICOLON>${PROJECT_SOURCE_DIR}/CMakeLists.txt"
    -DCHECK=api_names -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 10)
set(policy_names ${PROJECT_BINARY_DIR}/policy/api_names_fixture)
file(WRITE ${policy_names}/cogmaster.h "#define COGMASTER_KEPT 1\nint cogmaster_added(void);\n")
file(WRITE ${policy_names}/guide_a.md "Use `COGMASTER_KEPT`.\n")
file(WRITE ${policy_names}/guide_b.md "Use `cogmaster_removed`.\n")
set(policy_cmd ${CMAKE_COMMAND} -DHEADER=${policy_names}/cogmaster.h
  "-DDOC=${policy_names}/guide_a.md\\$<SEMICOLON>${policy_names}/guide_b.md" -DCHECK=api_names -P ${policy_scripts}/repository.cmake)
string(REPLACE ";" "$<SEMICOLON>" policy_cmd "${policy_cmd}")
cogmaster_add_test(NAME docs.api_names.self_test
  COMMAND ${CMAKE_COMMAND} "-DCMD=${policy_cmd}" -DCODE=1
    "-DREGEX=cogmaster_added is declared in the header but the guide never names it.*cogmaster_removed is named in the guide but the header does not declare it"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 10)

# The embedding guide's advertised content extensions must equal the adapter's,
# or a reader is told to open a format the core refuses. Reads both files.
cogmaster_add_test(NAME docs.libretro_extensions
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCHECK=docs_libretro_extensions -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 10)

# Each derived file has a notice, each notice has a file, and the libretro
# .info licence field agrees with both.
cogmaster_add_test(NAME policy.notices
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCHECK=notices -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 10)

# Fault prevented: user-facing wording that drifts from the is_experimental flag in either state (a README that says
# experimental after the flag left, or an over-claim while most identities are unknown), a planning label in user
# text, and a check that cannot fail. The self test builds one tree per fault from the real files and also asserts a
# passing flag-absent tree and a passing catalog-title table row.
# Timeout: 30 s floor; 2 x 1.22 s (windows-arm64), slowest of 1 run, run 43158408243.
cogmaster_add_test(NAME policy.claims_scoped
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCHECK=claims_scoped -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 30)
# Timeout: 60 s floor; 2 x 11.39 s (windows-arm64), slowest of 1 run, run 43158408243.
cogmaster_add_test(NAME policy.claims_scoped.self_test
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DOUT=${PROJECT_BINARY_DIR}/policy/claims
    -P ${CMAKE_CURRENT_LIST_DIR}/claims_cases.cmake
  LABELS policy TIMEOUT 60)

# Faults prevented: a Dependabot group that holds majors, which never
# auto-merges; a renamed group, which silently stops auto-merging; and a
# privileged trigger or checkout in the auto-merge workflow, which would run
# untrusted code with the App token. The self test scans a tree holding both
# bad files and expects the named failure from each.
cogmaster_add_test(NAME policy.dependabot
  COMMAND ${CMAKE_COMMAND} -DDIR=${PROJECT_SOURCE_DIR}/.github -DCHECK=dependabot -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 30)
set(policy_dependabot ${PROJECT_BINARY_DIR}/policy/dependabot_fixture)
file(REMOVE_RECURSE ${policy_dependabot})
file(WRITE ${policy_dependabot}/dependabot.yml
  "version: 2\nupdates:\n  - package-ecosystem: github-actions\n    directory: /\n    schedule:\n      interval: daily\n"
  "    commit-message:\n      prefix: ci\n    cooldown:\n      default-days: 7\n    groups:\n      all-actions:\n"
  "        update-types:\n          - minor\n          - patch\n          - major\n")
file(WRITE ${policy_dependabot}/workflows/dependabot-automerge.yml
  "on: pull_request_target\njobs:\n  merge:\n    if: github.event.pull_request.user.login == 'dependabot[bot]'\n"
  "    steps:\n      - uses: actions/checkout@v4\n      - run: echo \"$TITLE\" | grep -q 'the minor-patch group'\n")
set(policy_cmd ${CMAKE_COMMAND} -DDIR=${policy_dependabot} -DCHECK=dependabot -P ${policy_scripts}/repository.cmake)
string(REPLACE ";" "$<SEMICOLON>" policy_cmd "${policy_cmd}")
cogmaster_add_test(NAME policy.dependabot.self_test
  COMMAND ${CMAKE_COMMAND} "-DCMD=${policy_cmd}" -DCODE=1
    "-DREGEX=dependabot: dependabot.yml: group all-actions.*dependabot: dependabot.yml: update-types lists major.*dependabot: dependabot-automerge.yml: trigger pull_request_target.*dependabot: dependabot-automerge.yml: .*actions/checkout.*dependabot: dependabot.yml: interval daily.*dependabot: dependabot-automerge.yml: .*the minor-and-patch group"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 30)

# Fault prevented: a signature table keyed on the loaded title (a delay per
# header key), which a behaviour test on an owned fixture can never catch
# because the key never matches it. The check reads code only in the five
# files the sensor reaches. The self tests prove that it scans the hooks, that
# it fails on an initialised array in the sensor (braces or a string), that a
# // or /* inside a string literal does not blind it to the rest of the line or
# file, and that the hardware comments that name cartridges and titles do not
# trip it.
cogmaster_add_test(NAME policy.no_title_table
  COMMAND ${CMAKE_COMMAND} -DDIR=${PROJECT_SOURCE_DIR}/src -DCHECK=no_title_table -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 10)

# Fault prevented: a title-keyed table hiding in the cheat module, which the no_title_table file list cannot scan
# because that pattern rejects the mapper access the module uses legitimately. A title-keyed table needs a string
# literal, and the module's only literals are its two #include paths, so any other quote fails.
cogmaster_add_test(NAME policy.cheat_no_strings
  COMMAND ${CMAKE_COMMAND} -DDIR=${PROJECT_SOURCE_DIR}/src -DCHECK=cheat_module_strings -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 10)
function(no_title_table_case name gun ports regex)
  set(dir ${PROJECT_BINARY_DIR}/policy/no_title_table_${name})
  file(REMOVE_RECURSE ${dir})
  file(WRITE ${dir}/gun.c "${gun}")
  file(WRITE ${dir}/ports.c "${ports}")
  foreach(file io.c vdp.c vdp_render.c)
    file(WRITE ${dir}/${file} "int ${name}_unit;\n")
  endforeach()
  set(command ${CMAKE_COMMAND} -DDIR=${dir} -DCHECK=no_title_table -P ${policy_scripts}/repository.cmake)
  if(regex STREQUAL "")
    cogmaster_add_test(NAME policy.no_title_table.self_test.${name} COMMAND ${command}
      LABELS policy TIMEOUT 10)
  else()
    string(REPLACE ";" "$<SEMICOLON>" command "${command}")
    cogmaster_add_test(NAME policy.no_title_table.self_test.${name}
      COMMAND ${CMAKE_COMMAND} "-DCMD=${command}" -DCODE=1 "-DREGEX=${regex}" -P ${policy_scripts}/expect_fail.cmake
      LABELS policy TIMEOUT 10)
  endif()
endfunction()
set(no_title_clean "int a;\nint b;\nint c;\nint d;\nint e;\n")
no_title_table_case(array "int a;\nint b;\nint c;\nint d;\nstatic const unsigned char offs[] = {9, 19, 15};\n" "${no_title_clean}" "gun.c:5")
no_title_table_case(strarray "int a;\nint b;\nint c;\nint d;\nstatic const char offs[] = \"\\x09\\x13\";\n" "${no_title_clean}" "gun.c:5")
no_title_table_case(hook "${no_title_clean}" "int a;\nint b;\nint x = m->cart.rom != 0;\n" "ports.c:3")
no_title_table_case(strings "${no_title_clean}"
  "int a;\nint b;\nconst char *u = \"a//b\\\"//\"; int x = m->cart.rom[0];\nconst char *v = \"/*\";\nint y = m->cart.rom[1];\nconst char *w = \"*/\"; /* */ int z;\n"
  "ports.c:3.*ports.c:5")
no_title_table_case(comments
  "/* Each cart carries a title, a sha1 and\n   a crc32 that no code reads. */\nint a; // the cart title\n"
  "/* the cart\n   title\n*/ int b; /* sha1 */ int c; // crc32 of the cart\n" "")

# Fault prevented: an append-only register silently losing a named entry a must-have depends on while its
# verification digest still reads passed. The check asserts the first token of a line exactly, ignores growth,
# and names the register and entry when one is absent. The controls prove a removed entry fails and growth passes.
# The wasm32 twin of the SG self-test is named so an inventory edit that drops it cannot pass unnoticed.
set(register_presence_checks
  "tests/built/expected.txt|sg_board_castle"
  "tests/built/expected.txt|sg_board_othello"
  "tests/built/expected.txt|sg_board_dahjee_a"
  "tests/built/expected.txt|sg_board_dahjee_b"
  "tests/built/expected.txt|sg_board_scan"
  "tests/built/expected.txt|sg_board_tie"
  "tests/built/expected.txt|sg_modes_g1"
  "tests/built/expected.txt|sg_modes_g2"
  "tests/built/expected.txt|sg_modes_text"
  "tests/built/expected.txt|sg_modes_multi"
  "tests/roms/manifest.txt|tests/vectors/z80/sst-sample.bin"
  "tests/inventory/ci.txt|policy.register_presence"
  "tests/inventory/wasm32.txt|policy.register_presence"
  "tests/inventory/ci.txt|policy.register_presence.appended"
  "tests/inventory/wasm32.txt|policy.register_presence.appended"
  "tests/inventory/ci.txt|policy.register_presence.removed"
  "tests/inventory/wasm32.txt|policy.register_presence.removed"
  "tests/inventory/ci.txt|libretro.host.sgboard"
  "tests/inventory/ci.txt|libretro.host.sgboard.self_test"
  "tests/inventory/ci.txt|runner.hash.sg"
  "tests/inventory/ci.txt|runner.hash.sg.self_test"
  "tests/inventory/wasm32.txt|runner.hash.sg"
  "tests/inventory/wasm32.txt|runner.hash.sg.self_test")
string(REPLACE ";" "$<SEMICOLON>" register_presence_checks "${register_presence_checks}")
cogmaster_add_test(NAME policy.register_presence
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} "-DCHECKS=${register_presence_checks}"
    -P ${CMAKE_CURRENT_LIST_DIR}/register_presence.cmake
  LABELS policy TIMEOUT 10)

# Synthetic copies of the three registers. The removal fixture deletes the sg_board_castle line and the append
# fixture adds a line, so a check that accepts a loss or rejects growth fails. Copies are written with
# file(CONFIGURE ... NEWLINE_STYLE UNIX) so LF is exact on Windows and the first-token match is not broken.
set(register_presence_dir ${PROJECT_BINARY_DIR}/policy/register_presence)
file(REMOVE_RECURSE ${register_presence_dir})
function(register_presence_copy which)
  foreach(register tests/built/expected.txt tests/roms/manifest.txt tests/inventory/ci.txt)
    get_filename_component(dir "${register}" DIRECTORY)
    file(MAKE_DIRECTORY "${register_presence_dir}/${which}/${dir}")
    file(READ "${PROJECT_SOURCE_DIR}/${register}" content)
    string(REGEX REPLACE "\n$" "" content "${content}")
    if(register STREQUAL "tests/built/expected.txt")
      if(which STREQUAL "removed")
        string(REGEX REPLACE "sg_board_castle[^\n]*\n" "" content "${content}\n")
      else()
        set(content "${content}\nsg_append_control 0000\n")
      endif()
    else()
      set(content "${content}\n")
    endif()
    file(CONFIGURE OUTPUT "${register_presence_dir}/${which}/${register}" CONTENT "${content}"
      @ONLY NEWLINE_STYLE UNIX)
  endforeach()
endfunction()
register_presence_copy(removed)
register_presence_copy(appended)
set(register_presence_control ${CMAKE_CURRENT_LIST_DIR}/register_presence.cmake)
set(register_presence_removal ${CMAKE_COMMAND} -DROOT=${register_presence_dir}/removed
  "-DCHECKS=tests/built/expected.txt|sg_board_castle" -P ${register_presence_control})
string(REPLACE ";" "$<SEMICOLON>" register_presence_removal "${register_presence_removal}")
cogmaster_add_test(NAME policy.register_presence.removed
  COMMAND ${CMAKE_COMMAND} "-DCMD=${register_presence_removal}" -DCODE=1
    "-DREGEX=tests/built/expected.txt does not list sg_board_castle" -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 10)
cogmaster_add_test(NAME policy.register_presence.appended
  COMMAND ${CMAKE_COMMAND} -DROOT=${register_presence_dir}/appended
    "-DCHECKS=tests/built/expected.txt|sg_board_castle" -P ${register_presence_control}
  LABELS policy TIMEOUT 10)
set_tests_properties(policy.register_presence.appended PROPERTIES PASS_REGULAR_EXPRESSION "entries present")

include(${CMAKE_CURRENT_LIST_DIR}/e2e_cases.cmake)
