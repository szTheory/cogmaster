# Binary checks on the core library: its undefined symbols, its writable data
# and its public names, each run by the shared repository checker on the built
# archive. The two fixtures are negative controls built with the core's own
# flags, so each check fails on every lane where it runs.
set(abi_scripts ${CMAKE_CURRENT_LIST_DIR}/../cmake)
# MSVC sets no CMAKE_NM; llvm-nm reads its COFF archives.
set(abi_nm ${CMAKE_NM})
if(NOT abi_nm)
  find_program(COGMASTER_NM NAMES llvm-nm nm REQUIRED)
  set(abi_nm ${COGMASTER_NM})
endif()
set(abi_args -DNM=${abi_nm} "-DSYSTEM=${CMAKE_SYSTEM_NAME}/${CMAKE_SYSTEM_PROCESSOR}")

get_target_property(abi_options cogmaster COMPILE_OPTIONS)
foreach(fixture IN ITEMS libc global)
  add_library(cogmaster-abi-${fixture} STATIC ${CMAKE_CURRENT_LIST_DIR}/${fixture}_fixture.c)
  target_compile_options(cogmaster-abi-${fixture} PRIVATE ${abi_options})
  set_target_properties(cogmaster-abi-${fixture} PROPERTIES
    C_VISIBILITY_PRESET hidden
    POSITION_INDEPENDENT_CODE ON
    ARCHIVE_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests/abi)
  cogmaster_warnings(cogmaster-abi-${fixture})
endforeach()

foreach(mode IN ITEMS undefined globals symbols)
  cogmaster_add_test(NAME abi.${mode}
    COMMAND ${CMAKE_COMMAND} -DMODE=${mode} -DLIB=$<TARGET_FILE:cogmaster> ${abi_args}
      -DHEADER=${PROJECT_SOURCE_DIR}/include/cogmaster.h -DCHECK=abi -P ${abi_scripts}/repository.cmake
    LABELS abi TIMEOUT 30)
endforeach()

# CMake wraps a long message at a column that depends on the build path, so
# the regexes allow a line break anywhere in the finding's title.
foreach(case IN ITEMS "undefined;libc;unexpected[^:]*symbol:.*abort"
                      "globals;global;writable[^:]*symbol:.*counter")
  list(GET case 0 mode)
  list(GET case 1 fixture)
  list(GET case 2 regex)
  set(abi_cmd ${CMAKE_COMMAND} -DMODE=${mode} -DLIB=$<TARGET_FILE:cogmaster-abi-${fixture}>
    ${abi_args} -DCHECK=abi -P ${abi_scripts}/repository.cmake)
  string(REPLACE ";" "$<SEMICOLON>" abi_cmd "${abi_cmd}")
  cogmaster_add_test(NAME abi.${mode}.self_test
    COMMAND ${CMAKE_COMMAND} "-DCMD=${abi_cmd}" -DCODE=1 "-DREGEX=${regex}"
      -P ${abi_scripts}/expect_fail.cmake
    LABELS abi TIMEOUT 30)
endforeach()

# Every header name is in a versioned API test, so a declaration added after
# a release needs tests/api/v2.c and with it COGMASTER_API_VERSION 2. The self
# test reads a copy of the header with one extra function and no bump, and
# expects that function named.
cogmaster_add_test(NAME abi.api_version
  COMMAND ${CMAKE_COMMAND} -DHEADER=${PROJECT_SOURCE_DIR}/include/cogmaster.h
    -DAPI_DIR=${PROJECT_SOURCE_DIR}/tests/api -DCHECK=api_version -P ${abi_scripts}/repository.cmake
  LABELS abi TIMEOUT 10)
file(READ ${PROJECT_SOURCE_DIR}/include/cogmaster.h abi_header)
string(REPLACE "void cogmaster_destroy(cogmaster *m);"
  "void cogmaster_destroy(cogmaster *m);\ncogmaster_status cogmaster_added(cogmaster *m);"
  abi_header "${abi_header}")
file(WRITE ${PROJECT_BINARY_DIR}/tests/abi/added_function.h "${abi_header}")
set(abi_cmd ${CMAKE_COMMAND} -DHEADER=${PROJECT_BINARY_DIR}/tests/abi/added_function.h
  -DAPI_DIR=${PROJECT_SOURCE_DIR}/tests/api -DCHECK=api_version -P ${abi_scripts}/repository.cmake)
string(REPLACE ";" "$<SEMICOLON>" abi_cmd "${abi_cmd}")
cogmaster_add_test(NAME abi.api_version.self_test
  COMMAND ${CMAKE_COMMAND} "-DCMD=${abi_cmd}" -DCODE=1
    "-DREGEX=in no tests/api/vK.c with K <= [0-9]+: cogmaster_added" -P ${abi_scripts}/expect_fail.cmake
  LABELS abi TIMEOUT 10)

# The frozen API v1 program: every function, field and constant of version 1.
add_executable(cogmaster-test-api-v1 ${PROJECT_SOURCE_DIR}/tests/api/v1.c)
target_link_libraries(cogmaster-test-api-v1 PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-api-v1 PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-api-v1)
cogmaster_add_test(NAME abi.api_v1 COMMAND cogmaster-test-api-v1
  LABELS abi portable TIMEOUT 10)

# The API v2 program: every name version 2 adds.
add_executable(cogmaster-test-api-v2 ${PROJECT_SOURCE_DIR}/tests/api/v2.c)
target_link_libraries(cogmaster-test-api-v2 PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-api-v2 PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-api-v2)
# Timeout: 10 s floor; 2 x 0.00 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME abi.api_v2 COMMAND cogmaster-test-api-v2
  LABELS abi portable TIMEOUT 10)

# The public header compiles alone as C17 and as C++17 with warnings fatal.
add_executable(cogmaster-test-api-v3 ${PROJECT_SOURCE_DIR}/tests/api/v3.c)
target_link_libraries(cogmaster-test-api-v3 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v3)
# Fault prevented: absolute input or the appended result breaking legacy ABI calls.
cogmaster_add_test(NAME abi.api_v3 COMMAND cogmaster-test-api-v3
  LABELS abi portable TIMEOUT 10)

# Fault prevented: appending SMS1 or VDP diagnostics renumbering existing values.
add_executable(cogmaster-test-api-v4 ${PROJECT_SOURCE_DIR}/tests/api/v4.c)
target_link_libraries(cogmaster-test-api-v4 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v4)
cogmaster_add_test(NAME abi.api_v4 COMMAND cogmaster-test-api-v4
  LABELS abi portable TIMEOUT 10)

# Fault prevented: a header that only the core's own build, with its own
# flags and language, can compile. C++ is enabled here only; an embedding
# project never meets it. The targets are built only by these tests, which
# share the build tree and so take turns.
enable_language(CXX)
add_executable(cogmaster-test-api-v5 ${PROJECT_SOURCE_DIR}/tests/api/v5.c)
target_link_libraries(cogmaster-test-api-v5 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v5)
cogmaster_add_test(NAME abi.api_v5 COMMAND cogmaster-test-api-v5
  LABELS abi portable TIMEOUT 10)
add_library(cogmaster_header_c17 OBJECT EXCLUDE_FROM_ALL
  ${CMAKE_CURRENT_LIST_DIR}/../header/header.c)
add_library(cogmaster_header_cxx17 OBJECT EXCLUDE_FROM_ALL
  ${CMAKE_CURRENT_LIST_DIR}/../header/header.cpp)
set_target_properties(cogmaster_header_cxx17 PROPERTIES
  CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
cogmaster_warnings(cogmaster_header_c17)
foreach(abi_target IN ITEMS cogmaster_header_c17 cogmaster_header_cxx17)
  target_include_directories(${abi_target} PRIVATE
    ${PROJECT_SOURCE_DIR}/include ${PROJECT_BINARY_DIR}/generated)
  target_compile_options(${abi_target} PRIVATE
    $<$<COMPILE_LANG_AND_ID:C,GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Werror>
    $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Werror>
    $<$<COMPILE_LANG_AND_ID:C,MSVC>:/W4 /WX /TC>
    $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/W4 /WX /TP>)
endforeach()
foreach(abi_lang IN ITEMS c17 cxx17)
  cogmaster_add_test(NAME abi.header.${abi_lang}
    COMMAND ${CMAKE_COMMAND} --build ${PROJECT_BINARY_DIR}
      --target cogmaster_header_${abi_lang} --config $<CONFIG>
    LABELS abi TIMEOUT 120)
  set_tests_properties(abi.header.${abi_lang} PROPERTIES RESOURCE_LOCK build_tree)
endforeach()

# On the nofp lane, a fixture holding one double division must fail to build
# under -mgeneral-regs-only with GCC's own diagnostic (AArch64 names the
# option; x86-64 refuses the SSE register a double travels in). Fault
# prevented: a flag that stopped rejecting floating point, so the lane passes
# on a core that uses it. The fixture is built only inside this test.
if(COGMASTER_NOFP)
  set(abi_cmd ${CMAKE_C_COMPILER} -std=c17 -mgeneral-regs-only
    -c ${CMAKE_CURRENT_LIST_DIR}/nofp_fixture.c -o ${PROJECT_BINARY_DIR}/tests/abi/nofp_fixture.o)
  string(REPLACE ";" "$<SEMICOLON>" abi_cmd "${abi_cmd}")
  cogmaster_add_test(NAME abi.nofp_fixture
    COMMAND ${CMAKE_COMMAND} "-DCMD=${abi_cmd}" -DCODE=1
      "-DREGEX=general-regs-only[^ ]* is incompatible with the use of floating-point.types|SSE register (return|argument) with SSE disabled"
      -P ${abi_scripts}/expect_fail.cmake
    LABELS abi TIMEOUT 30)
endif()

# Fault prevented: battery API tags, knowledge and status values changing silently.
add_executable(cogmaster-test-api-v6 ${PROJECT_SOURCE_DIR}/tests/api/v6.c)
target_link_libraries(cogmaster-test-api-v6 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v6)
cogmaster_add_test(NAME abi.api_v6 COMMAND cogmaster-test-api-v6 LABELS abi portable TIMEOUT 10)

# Fault prevented: raw import disappearing or its argument contract changing.
add_executable(cogmaster-test-api-v7 ${PROJECT_SOURCE_DIR}/tests/api/v7.c)
target_link_libraries(cogmaster-test-api-v7 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v7)
cogmaster_add_test(NAME abi.api_v7 COMMAND cogmaster-test-api-v7 LABELS abi portable TIMEOUT 10)
# Fault prevented: adding a display observation breaks earlier result layouts.
add_executable(cogmaster-test-api-v8 ${PROJECT_SOURCE_DIR}/tests/api/v8.c)
target_link_libraries(cogmaster-test-api-v8 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v8)
cogmaster_add_test(NAME abi.api_v8 COMMAND cogmaster-test-api-v8 LABELS abi portable TIMEOUT 10)

# Fault prevented: the audio drain, the trace log and the FM profile field
# changing their layout or contract silently.
add_executable(cogmaster-test-api-v9 ${PROJECT_SOURCE_DIR}/tests/api/v9.c)
target_link_libraries(cogmaster-test-api-v9 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v9)
cogmaster_add_test(NAME abi.api_v9 COMMAND cogmaster-test-api-v9 LABELS abi portable TIMEOUT 10)

# Fault prevented: the board constants or the appended cart_info fields moving the version 9
# layout, or a caller with the older size having an appended byte written.
add_executable(cogmaster-test-api-v10 ${PROJECT_SOURCE_DIR}/tests/api/v10.c)
target_link_libraries(cogmaster-test-api-v10 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v10)
cogmaster_add_test(NAME abi.api_v10 COMMAND cogmaster-test-api-v10 LABELS abi portable TIMEOUT 10)

# Fault prevented: the 93C46 board constant being renumbered or colliding with an earlier board,
# or the version numbers a state refusal rests on not moving together.
add_executable(cogmaster-test-api-v11 ${PROJECT_SOURCE_DIR}/tests/api/v11.c)
target_link_libraries(cogmaster-test-api-v11 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v11)
cogmaster_add_test(NAME abi.api_v11 COMMAND cogmaster-test-api-v11 LABELS abi portable TIMEOUT 10)

# Fault prevented: a version bump or appended field that nobody pinned, so a host built against the
# previous header misreads the structs.
add_executable(cogmaster-test-api-v12 ${PROJECT_SOURCE_DIR}/tests/api/v12.c)
target_link_libraries(cogmaster-test-api-v12 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v12)
cogmaster_add_test(NAME abi.api_v12 COMMAND cogmaster-test-api-v12 LABELS abi portable TIMEOUT 10)

# Fault prevented: a version bump or appended constant that nobody pinned, so a host built against
# the previous header misreads the device numbers.
add_executable(cogmaster-test-api-v13 ${PROJECT_SOURCE_DIR}/tests/api/v13.c)
target_link_libraries(cogmaster-test-api-v13 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v13)
cogmaster_add_test(NAME abi.api_v13 COMMAND cogmaster-test-api-v13 LABELS abi portable TIMEOUT 10)

# Fault prevented: a version bump or appended field that nobody pinned, so the media layout moves
# silently and a host built against the previous header passes a struct the core misreads.
add_executable(cogmaster-test-api-v14 ${PROJECT_SOURCE_DIR}/tests/api/v14.c)
target_link_libraries(cogmaster-test-api-v14 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v14)
cogmaster_add_test(NAME abi.api_v14 COMMAND cogmaster-test-api-v14 LABELS abi portable TIMEOUT 10)

# Fault prevented: an API 15 addition nobody pinned, or a format revision that
# moved without its header pin, so a host built against v15 misreads a struct
# or accepts a stale format.
add_executable(cogmaster-test-api-v15 ${PROJECT_SOURCE_DIR}/tests/api/v15.c)
target_link_libraries(cogmaster-test-api-v15 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v15)
# Timeout: 10 s floor; 2 x 0.24 s, slowest of 10 runs, run 48475404538.
cogmaster_add_test(NAME abi.api_v15 COMMAND cogmaster-test-api-v15 LABELS abi portable TIMEOUT 10)

# Fault prevented: the SG-1000 machine value or the API 16 version numbers
# going unpinned, so a host built against the previous header cannot learn
# that machine 4 now loads.
add_executable(cogmaster-test-api-v16 ${PROJECT_SOURCE_DIR}/tests/api/v16.c)
target_link_libraries(cogmaster-test-api-v16 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v16)
# Timeout: 10 s floor; the load path is a fixed 1 KiB image, run once.
cogmaster_add_test(NAME abi.api_v16 COMMAND cogmaster-test-api-v16 LABELS abi portable TIMEOUT 10)

# Fault prevented: the size-tagged cheat struct, its statuses or its two entry
# points going unpinned, so a host built against the previous header misreads
# the registration surface.
add_executable(cogmaster-test-api-v17 ${PROJECT_SOURCE_DIR}/tests/api/v17.c)
target_link_libraries(cogmaster-test-api-v17 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v17)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v17 COMMAND cogmaster-test-api-v17 LABELS abi portable TIMEOUT 10)

# Fault prevented: API 18's 16-byte cheat struct, its kind field and the two
# kind constants going unpinned, so a host built against the previous header
# cannot tell kind is read and a 12-byte legacy caller stays a Game Genie add.
add_executable(cogmaster-test-api-v18 ${PROJECT_SOURCE_DIR}/tests/api/v18.c)
target_link_libraries(cogmaster-test-api-v18 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v18)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v18 COMMAND cogmaster-test-api-v18 LABELS abi portable TIMEOUT 10)

# Fault prevented: API 19's third cheat kind going unpinned, so a 16-byte
# caller cannot tell an X-Terminator add from a Pro Action Replay one and a
# 12-byte legacy caller loses its Game Genie meaning.
add_executable(cogmaster-test-api-v19 ${PROJECT_SOURCE_DIR}/tests/api/v19.c)
target_link_libraries(cogmaster-test-api-v19 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v19)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v19 COMMAND cogmaster-test-api-v19 LABELS abi portable TIMEOUT 10)

# Fault prevented: an API 20 field nobody pinned, so a host built against the
# previous header misreads cogmaster_info and a 76-byte caller sees a byte the
# core wrote past its declared size.
add_executable(cogmaster-test-api-v20 ${PROJECT_SOURCE_DIR}/tests/api/v20.c)
target_link_libraries(cogmaster-test-api-v20 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v20)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v20 COMMAND cogmaster-test-api-v20 LABELS abi portable TIMEOUT 10)

# Fault prevented: API 21's machine value going unpinned, so a host cannot tell
# an SC-3000 load from an SG-1000 one and the 2 KiB window goes unasserted.
add_executable(cogmaster-test-api-v21 ${PROJECT_SOURCE_DIR}/tests/api/v21.c)
target_link_libraries(cogmaster-test-api-v21 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v21)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v21 COMMAND cogmaster-test-api-v21 LABELS abi portable TIMEOUT 10)

# Fault prevented: the public keyboard matrix going unpinned, so a host built
# against the previous header cannot tell a 48-byte caller its keys are none
# and a set reserved bit goes unrefused.
add_executable(cogmaster-test-api-v22 ${PROJECT_SOURCE_DIR}/tests/api/v22.c)
target_link_libraries(cogmaster-test-api-v22 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v22)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v22 COMMAND cogmaster-test-api-v22 LABELS abi portable TIMEOUT 10)

# Fault prevented: the public Megacart board name going unpinned, so a host
# built against the previous header cannot name board 11 and a 4 MiB body's
# profile refusal goes unasserted.
add_executable(cogmaster-test-api-v23 ${PROJECT_SOURCE_DIR}/tests/api/v23.c)
target_link_libraries(cogmaster-test-api-v23 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v23)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v23 COMMAND cogmaster-test-api-v23 LABELS abi portable TIMEOUT 10)

# Fault prevented: the public Janggun board name going unpinned, so a host built against the
# previous header cannot name board 12 and a $6000/$A000 page or a bit-reversed read goes unasserted.
add_executable(cogmaster-test-api-v24 ${PROJECT_SOURCE_DIR}/tests/api/v24.c)
target_link_libraries(cogmaster-test-api-v24 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v24)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v24 COMMAND cogmaster-test-api-v24 LABELS abi portable TIMEOUT 10)

# Fault prevented: the public MkII Multicart board name going unpinned, so a host built against the
# previous header cannot name board 15 and a 2 MiB body's latch, 32 KiB RAM window or profile
# refusal goes unasserted.
add_executable(cogmaster-test-api-v25 ${PROJECT_SOURCE_DIR}/tests/api/v25.c)
target_link_libraries(cogmaster-test-api-v25 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v25)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v25 COMMAND cogmaster-test-api-v25 LABELS abi portable TIMEOUT 10)

# Fault prevented: the public SG-1000 Card Catcher board name going unpinned, so a host built
# against the previous header cannot name board 16 and its $8000-$BFFF $FF window goes unasserted.
add_executable(cogmaster-test-api-v26 ${PROJECT_SOURCE_DIR}/tests/api/v26.c)
target_link_libraries(cogmaster-test-api-v26 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v26)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v26 COMMAND cogmaster-test-api-v26 LABELS abi portable TIMEOUT 10)

# Fault prevented: the older-state load or its oldest revision going unpinned, so a host built
# against this header cannot keep a player's states across an update.
add_executable(cogmaster-test-api-v27 ${PROJECT_SOURCE_DIR}/tests/api/v27.c)
target_link_libraries(cogmaster-test-api-v27 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v27)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v27 COMMAND cogmaster-test-api-v27 LABELS abi portable TIMEOUT 10)

# Fault prevented: the battery opt-in or the assumed knowledge value going unpinned, so a host
# built against this header cannot ask for a save span or tell a guess from a fact.
add_executable(cogmaster-test-api-v28 ${PROJECT_SOURCE_DIR}/tests/api/v28.c)
target_link_libraries(cogmaster-test-api-v28 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-api-v28)
# Timeout: 10 s provisional floor; no measured run yet.
cogmaster_add_test(NAME abi.api_v28 COMMAND cogmaster-test-api-v28 LABELS abi portable TIMEOUT 10)
