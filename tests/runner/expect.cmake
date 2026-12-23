# Fault prevented: an accepted expectation is ignored or becomes its own golden.
if(CMAKE_SCRIPT_MODE_FILE)
  file(MAKE_DIRECTORY "${OUT}")
  function(check code regex body)
    if(body MATCHES "\n$")
      file(CONFIGURE OUTPUT "${OUT}/case.expect" CONTENT "${body}" NEWLINE_STYLE UNIX @ONLY)
    else()
      file(WRITE "${OUT}/case.expect" "${body}")
    endif()
    execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 20 --expect "${OUT}/case.expect" ${ARGN}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "${code}" OR NOT "${out}${err}" MATCHES "${regex}")
      message(FATAL_ERROR "predicate expected exit ${code} / ${regex}, got ${rc}: ${out}${err}")
    endif()
  endfunction()
  file(CONFIGURE OUTPUT "${OUT}/card.expect" NEWLINE_STYLE UNIX @ONLY CONTENT "frame@1=e14d77ce564f0b1498f703134e82e6c1fc718a27c94e49b5a35b95a981857ae7\nram@2:$C200=00\n")
  execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 2 --expect "${OUT}/card.expect"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT out MATCHES "predicate.*pass")
    message(FATAL_ERROR "accepted independent frame/RAM predicates: expected exit 0 and pass, got ${rc}: ${out}${err}")
  endif()
  string(REGEX MATCHALL "predicate kind=" judged "${out}")
  list(LENGTH judged count)
  if(NOT count EQUAL 2 OR NOT out MATCHES "execution machine=1 region=1 tv=1.*script_sha256=")
    message(FATAL_ERROR "multiple requested frames were not judged once with resolved facts")
  endif()
  # Kind 4 is judged in the same run, and an audio case does not change what the picture case observes.
  string(REGEX MATCH "kind=0 frame=1 [^\n]* observed_frame=([0-9a-f]+)" ignored "${out}")
  set(plain_frame "${CMAKE_MATCH_1}")
  if("${plain_frame}" STREQUAL "")
    message(FATAL_ERROR "the picture case printed no observed hash:\n${out}")
  endif()
  execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 2 --hash-audio
    RESULT_VARIABLE rc OUTPUT_VARIABLE sound ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT sound MATCHES "audio-transitions 2 count [0-9]+ sha256 ([0-9a-f]+)\n")
    message(FATAL_ERROR "--frames 2 --hash-audio: exit ${rc}: ${sound}${err}")
  endif()
  file(CONFIGURE OUTPUT "${OUT}/card-audio.expect" NEWLINE_STYLE UNIX @ONLY CONTENT "frame@1=e14d77ce564f0b1498f703134e82e6c1fc718a27c94e49b5a35b95a981857ae7\nram@2:$C200=00\naudio@2=${CMAKE_MATCH_1}\n")
  execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 2 --expect "${OUT}/card-audio.expect"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out_audio ERROR_VARIABLE err)
  string(REGEX MATCHALL "predicate kind=" judged "${out_audio}")
  list(LENGTH judged count)
  string(REGEX MATCH "kind=0 frame=1 [^\n]* observed_frame=([0-9a-f]+)" ignored "${out_audio}")
  if(NOT rc STREQUAL "0" OR NOT count EQUAL 3 OR NOT out_audio MATCHES "predicate kind=4 frame=2 address=0000 pass observed_audio=[0-9a-f]+ transitions=[0-9]+"
      OR NOT "${CMAKE_MATCH_1}" STREQUAL "${plain_frame}")
    message(FATAL_ERROR "an audio case changed the picture or was not judged: exit ${rc}\n${out_audio}${err}")
  endif()
  check(3 "predicate.*fail" "frame@2=014d77ce564f0b1498f703134e82e6c1fc718a27c94e49b5a35b95a981857ae7\n")
  check(3 "predicate.*fail" "ram@2:$C200=01\n")
  check(3 "display=0 distinct_at_least=1 first_fault=0" "boots@20\n")
  check(3 "predicate.*fail" "mailbox@2\n")
  foreach(body IN ITEMS "" "\n" "audio@1=00\n" "boots@0\n" "boots@21\n" "boots@4294967296\n"
      "boots@-1\n" "boots@1x\n" "frame@1=0\n" "ram@1:$10000=00\n" "ram@1:$BFFF=00\n"
      "ram@1:$C000=100\n" "ram@1:$C000=-1\n" "ram@1:$C000=GG\n" "boots@1")
    check(2 "expectation file error" "${body}")
  endforeach()
  string(REPEAT "0" 256 huge)
  check(2 "expectation file error" "${huge}\n")
  string(REPEAT "boots@1\n" 65 huge)
  check(2 "expectation file error" "${huge}")
  foreach(args IN ITEMS "--trace;first-fault" "--mailbox" "--probe")
    execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 20 --expect "${OUT}/card.expect" ${args}
      RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
    if(NOT rc STREQUAL "2")
      message(FATAL_ERROR "conflicting run options must exit 2")
    endif()
  endforeach()
  execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 1000001 --expect "${OUT}/card.expect"
    RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  if(NOT rc STREQUAL "2")
    message(FATAL_ERROR "expectation run must enforce frame cap before running")
  endif()
  execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 1 --expect "${OUT}/absent.expect"
    RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  if(NOT rc STREQUAL "1")
    message(FATAL_ERROR "missing expectation file is infrastructure failure")
  endif()
  check(77 "unsupported" "boots@20\n" --machine gg --region pal)
  check(3 "first_fault=1.*fault frame=.*kind=ed_undefined" "boots@20\n" "${SEEDS}/ed-00.sms")
  check(3 "display=1 distinct_at_least=1 first_fault=0" "boots@20\n" "${SEEDS}/static-display.sms")
  if(EXISTS "${FIXTURES}/vdp_lines_192.sms")
    check(0 "display=1 distinct_at_least=2 first_fault=0" "boots@20\nmailbox@20\n"
      "${FIXTURES}/vdp_lines_192.sms")
    check(3 "predicate.*fail" "mailbox@1\n" "${FIXTURES}/vdp_lines_192.sms")
    file(READ "${INPUT}" script)
    string(REPEAT "p1=00 p2=00 pause=0 reset=0 start=0\n" 6 extra)
    file(WRITE "${OUT}/play.input" "${script}${extra}")
    check(0 "predicate.*pass" "ram@14:$C200=02\n" --input "${OUT}/play.input" "${FIXTURES}/boot_to_play.sms")
  endif()
  # Fault prevented: the owned 4 MiB image's 32 KiB window going unproved because the fixture is
  # absent and the play is silently skipped. A skip would leave ram_size=32768 untested, so an
  # absent fixture fails loudly instead. Button 1 held on frame 1 reaches the fixture's two-entry
  # menu, and the pinned frame proves the picture rather than a vacuous pass.
  if(NOT EXISTS "${FIXTURES}/megacart_4m.bin")
    message(FATAL_ERROR "the owned 4 MiB fixture is missing: ${FIXTURES}/megacart_4m.bin")
  endif()
  set(megacart_input "p1=10 p2=00 pause=0 reset=0 start=0\n")
  foreach(i RANGE 2 10)
    string(APPEND megacart_input "p1=00 p2=00 pause=0 reset=0 start=0\n")
  endforeach()
  file(CONFIGURE OUTPUT "${OUT}/megacart.input" CONTENT "${megacart_input}" NEWLINE_STYLE UNIX @ONLY)
  file(CONFIGURE OUTPUT "${OUT}/megacart.expect" CONTENT "frame@10=${PIN0}\n" NEWLINE_STYLE UNIX @ONLY)
  execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 10 --expect "${OUT}/megacart.expect"
    --machine sc3000 --video-mode sms --region ntsc-u --input "${OUT}/megacart.input"
    "${FIXTURES}/megacart_4m.bin"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT out MATCHES "predicate.*pass"
      OR NOT out MATCHES "execution machine=5 [^\n]*video=1[^\n]*mapper=11[^\n]*ram_size=32768\n")
    message(FATAL_ERROR "the 4 MiB play: expected exit 0, a passing predicate and machine=5 video=1 mapper=11 ram_size=32768, got ${rc}: ${out}${err}")
  endif()
  execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 2 --expect "${OUT}/card.expect"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT out MATCHES "execution machine=1 [^\n]*ram_size=8192\n")
    message(FATAL_ERROR "the test-card contrast: expected exit 0 and machine=1 ram_size=8192, got ${rc}: ${out}${err}")
  endif()
  message(STATUS "predicate pass/mismatch/usage/refusal/infrastructure and HALT smoke controls passed")
  return()
endif()
string(REPLACE ";" "$<SEMICOLON>" expect_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
cogmaster_add_test(NAME runner.expect.predicates
  COMMAND ${CMAKE_COMMAND} -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${expect_emulator}"
    -DOUT=${PROJECT_BINARY_DIR}/tests/expect -DFIXTURES=${PROJECT_BINARY_DIR}/fixtures
    -DSEEDS=${PROJECT_BINARY_DIR}/tests/seeds
    -DINPUT=${PROJECT_BINARY_DIR}/tests/play.input -DPIN0=${COGMASTER_MEGACART_MENU_BLOCK0_SHA256}
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS portable runner TIMEOUT 30)
