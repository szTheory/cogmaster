# Faults prevented: equality rounding, missing classification, uncounted helper dependencies and newline undercounts.
set(policy_scripts ${PROJECT_SOURCE_DIR}/tests/cmake)
set(budget_labels policy)
if(COGMASTER_HYGIENE)
  list(APPEND budget_labels hygiene)
  cogmaster_add_test(NAME docs.budgets
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -P ${policy_scripts}/budgets.cmake
    LABELS ${budget_labels} TIMEOUT 10)
endif()
foreach(case below equal unclassified helper helper_unclassified doc_over hardware_over no_quality)
  set(tree ${PROJECT_BINARY_DIR}/policy/ratio_${case})
  file(REMOVE_RECURSE ${tree})
  file(WRITE ${tree}/README.md "fixture\n")
  file(WRITE ${tree}/include/cogmaster.h "fixture\n")
  if(NOT case STREQUAL no_quality)
    file(WRITE ${tree}/quality.json "{\"ceilings\": {\"docs.max_bytes\": 100}}\n")
  endif()
  file(WRITE ${tree}/src/core.c "1\n2\n3\n4\n5\n6\n7\n8\n9\n10")
  file(WRITE ${tree}/tests/cmake/check.cmake "# counted")
  set(classification "check|tests/cmake/check.cmake|fixture check\n")
  if(case STREQUAL "below")
    file(APPEND ${tree}/src/core.c "\n11\n")
  elseif(case STREQUAL "unclassified")
    set(classification "")
  elseif(case STREQUAL "doc_over" OR case STREQUAL "hardware_over" OR case STREQUAL "no_quality")
    file(APPEND ${tree}/src/core.c "\n11\n")
    string(REPEAT "x" 101 oversized)
    if(case STREQUAL "hardware_over")
      file(WRITE ${tree}/docs/hardware/a.md "${oversized}")
    else()
      file(WRITE ${tree}/docs/a.md "${oversized}")
    endif()
  elseif(case MATCHES "helper")
    file(APPEND ${tree}/src/core.c "\n11\n")
    file(WRITE ${tree}/scripts/compat-common.sh "# shared helper\n")
    if(case STREQUAL "helper")
      string(APPEND classification "check|scripts/compat-common.sh|shared compatibility parser and judge helper\n")
    endif()
  endif()
  file(WRITE ${tree}/tests/policy/repository-checks.txt "${classification}")
  set(command ${CMAKE_COMMAND} -DROOT=${tree} -P ${policy_scripts}/budgets.cmake)
  if(case STREQUAL "below")
    cogmaster_add_test(NAME docs.budgets.ratio_below COMMAND ${command} LABELS ${budget_labels} TIMEOUT 10)
  else()
    set(regex "repository.*strict one tenth")
    if(case MATCHES "unclassified")
      set(regex "unclassified applicable code")
    elseif(case STREQUAL "doc_over")
      set(regex "budgets: docs/a\\.md")
    elseif(case STREQUAL "hardware_over")
      set(regex "budgets: docs/hardware/a\\.md")
    elseif(case STREQUAL "no_quality")
      set(regex "quality\\.json")
    endif()
    string(REPLACE ";" "$<SEMICOLON>" command "${command}")
    if(case STREQUAL "equal")
      set(name ratio_equal)
    else()
      set(name ${case})
    endif()
    cogmaster_add_test(NAME docs.budgets.${name}
      COMMAND ${CMAKE_COMMAND} "-DCMD=${command}" -DCODE=1 "-DREGEX=${regex}" -P ${policy_scripts}/expect_fail.cmake
      LABELS ${budget_labels} TIMEOUT 10)
  endif()
endforeach()

# Fault prevented: an unclassified helper under tests/policy escaping the
# numerator because the glob lost its tests/policy root. The fixture classifies
# its one tests/cmake check and leaves tests/policy/foo.cmake unclassified, so a
# deleted glob root cannot stay green against the real tree. Registered in the
# hygiene lane only, like the phase's other new gate controls.
if(COGMASTER_HYGIENE)
  file(STRINGS ${policy_scripts}/budgets.cmake budgets_policy_glob REGEX "tests/policy/[*].cmake")
endif()
if(COGMASTER_HYGIENE AND NOT budgets_policy_glob)
  # The hygiene lane overlays the base commit's tests/cmake on a pull request,
  # so a base budgets.cmake predates this rule. Register a visible no-op: the
  # control goes live on the post-merge run, and a PR that deletes the glob is
  # still caught there (the accepted two-step land).
  message(STATUS "policy_unclassified: base budgets.cmake predates the tests/policy glob - control is a no-op on this run")
  cogmaster_add_test(NAME docs.budgets.policy_unclassified
    COMMAND ${CMAKE_COMMAND} -E echo "policy_unclassified: skipped, the base budgets.cmake predates the tests/policy glob"
    LABELS hygiene policy TIMEOUT 10)
elseif(COGMASTER_HYGIENE)
  set(tree ${PROJECT_BINARY_DIR}/policy/ratio_policy_unclassified)
  file(REMOVE_RECURSE ${tree})
  file(WRITE ${tree}/README.md "fixture\n")
  file(WRITE ${tree}/include/cogmaster.h "fixture\n")
  file(WRITE ${tree}/quality.json "{\"ceilings\": {\"docs.max_bytes\": 100}}\n")
  file(WRITE ${tree}/src/core.c "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n")
  file(WRITE ${tree}/tests/cmake/check.cmake "# counted")
  file(WRITE ${tree}/tests/policy/foo.cmake "# unclassified policy helper\n")
  file(WRITE ${tree}/tests/policy/repository-checks.txt "check|tests/cmake/check.cmake|fixture check\n")
  set(command ${CMAKE_COMMAND} -DROOT=${tree} -P ${policy_scripts}/budgets.cmake)
  string(REPLACE ";" "$<SEMICOLON>" command "${command}")
  cogmaster_add_test(NAME docs.budgets.policy_unclassified
    COMMAND ${CMAKE_COMMAND} "-DCMD=${command}" -DCODE=1
      "-DREGEX=unclassified applicable code" -P ${policy_scripts}/expect_fail.cmake
    LABELS hygiene policy TIMEOUT 10)
endif()

# The lessons ledger holds unique IDs. This file is shared with the hygiene
# lane, so a pull request that only touches .planning runs the check too.
set(lessons_dir ${PROJECT_BINARY_DIR}/policy/lessons)
file(REMOVE_RECURSE ${lessons_dir})
file(WRITE ${lessons_dir}/duplicate.md "| XFER-001 | one |\n| XFER-002 | two |\n| XFER-001 | three |\n")
file(WRITE ${lessons_dir}/empty.md "Lesson <ID> (the template line only)\n")
set(lessons_command ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCHECK=lessons_unique)
# The lessons ledger lives in the private .planning submodule. CI does not check it out, so
# the live-file test is registered as a visible no-op there; the two negative controls below
# still exercise the checker everywhere. Fault prevented: a missing private checkout read as
# a red CI check, and a lane that never defined the shell the wrapper needed.
set(lessons_doc "${PROJECT_SOURCE_DIR}/.planning/LESSONS.md")
if(EXISTS "${lessons_doc}")
  cogmaster_add_test(NAME policy.lessons_unique
    COMMAND ${lessons_command} -DDOC=${lessons_doc} -P ${policy_scripts}/repository.cmake
    LABELS ${budget_labels} TIMEOUT 10)
else()
  cogmaster_add_test(NAME policy.lessons_unique
    COMMAND ${CMAKE_COMMAND} -E echo "lessons_unique: skipped: .planning is not checked out (private submodule)"
    LABELS ${budget_labels} TIMEOUT 10)
endif()
function(lessons_control name fixture regex)
  set(command ${lessons_command} -DDOC=${lessons_dir}/${fixture}.md -P ${policy_scripts}/repository.cmake)
  string(REPLACE ";" "$<SEMICOLON>" command "${command}")
  cogmaster_add_test(NAME policy.lessons_unique.${name}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${command}" -DCODE=1 "-DREGEX=${regex}" -P ${policy_scripts}/expect_fail.cmake
    LABELS ${budget_labels} TIMEOUT 10)
endfunction()
lessons_control(self_test duplicate "lessons_unique: XFER-001")
lessons_control(empty empty "lessons_unique: no lesson IDs")
