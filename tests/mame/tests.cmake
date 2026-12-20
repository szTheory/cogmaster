# The MAME comparison tool's self-test. The comparator is plain C and portable,
# but it has never compiled under cogmaster_warnings' -Wconversion and
# -Wsign-conversion, so the target carries the narrower flags the nightly used.
# Not registered in wasm32, which cannot run the host-built tool; be32 and asan
# share the ci inventory and do register it.
if(NOT COGMASTER_INVENTORY STREQUAL "wasm32")
  add_executable(cogmaster-mame-compare ${CMAKE_CURRENT_LIST_DIR}/mame_compare.c)
  if(MSVC)
    target_compile_options(cogmaster-mame-compare PRIVATE /W4 /utf-8)
  else()
    target_compile_options(cogmaster-mame-compare PRIVATE -Wall -Wextra -Werror)
  endif()
  set_target_properties(cogmaster-mame-compare PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
  # Fault prevented: a change that breaks the comparator's picture comparison or
  # one of its palette modes, which no pull request would otherwise run.
  # Timeout: 20 s floor; the self-test builds its own inputs in memory.
  cogmaster_add_test(NAME mame.compare_self_test
    COMMAND cogmaster-mame-compare --self-test LABELS portable TIMEOUT 20)
endif()
