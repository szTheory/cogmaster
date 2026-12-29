# Fault prevented: a diagnose line that leaks a digest, an opcode or a path, or a frame-600 verdict
# that drifts from --expect boots@600.
if(CMAKE_SCRIPT_MODE_FILE)
  file(MAKE_DIRECTORY "${OUT}")
  file(CONFIGURE OUTPUT "${OUT}/boots600.expect" CONTENT "boots@600\n" NEWLINE_STYLE UNIX @ONLY)
  set(num "([0-9]+|none)")
  set(shape "^diagnose 3 verdict600=(pass|fail) first_display=${num} first_nonblank=${num}")
  string(APPEND shape " first_change=${num} distinct600=[1-8] distinct1800=[1-8] ram=(live|still)")
  string(APPEND shape " fault=[a-z_]+ dev=[a-z]+ pc=([0-9A-F][0-9A-F][0-9A-F][0-9A-F]|none)")
  string(APPEND shape " pcslot=([0-4]|none) where=(rom|slot2|ram|mapper|cpu|vdp|unknown|none)")
  string(APPEND shape " fault_frame=(0|1-9|10-99|100-599|600\\+|none)")
  string(APPEND shape " order=(before|after|nopicture|none) mapper=[a-z0-9_]+ source=(none|db|header|heuristic|default)")
  string(APPEND shape " vdpmode=(none|graphics1|text|graphics2|mixed|multicolor|mode4|invalid|sms2only)")
  string(APPEND shape " faddr=(fffc|fffd-f|other|none) pow2=(y|n)")
  string(APPEND shape " size=(le16k|le32k|le48k|le64k|le128k|le256k|le512k|gt512k) header=(none|valid|bad)")
  set(seven "[0-9][0-9]?[0-9]?[0-9]?[0-9]?[0-9]?[0-9]?")
  string(APPEND shape " open_bus=${seven} unmapped=${seven} vdpnib=([0-9]|1[0-5]) display=(on|off)$")
  set(checked 0)
  set(want_checked 11)
  set(diag_last "")
  function(diag path)
    get_filename_component(name "${path}" NAME)
    if(NOT EXISTS "${path}")
      message(FATAL_ERROR "diagnose fixture missing: ${name}")
    endif()
    execute_process(COMMAND ${EMULATOR} "${RUN}" --diagnose "${path}" RESULT_VARIABLE rc
      OUTPUT_VARIABLE out ERROR_VARIABLE err)
    # The ci-msvc lanes write stdout in text mode, so the line ends CRLF there.
    string(REPLACE "\r" "" out "${out}")
    string(REGEX REPLACE "\n$" "" out "${out}")
    if(NOT rc STREQUAL "0" OR out MATCHES "\n" OR NOT out MATCHES "${shape}"
        OR out MATCHES "observed_frame|op=|/|\\\\")
      message(FATAL_ERROR "${name}: not one closed line (exit ${rc}): ${out}${err}")
    endif()
    execute_process(COMMAND ${EMULATOR} "${RUN}" --frames 600 --expect "${OUT}/boots600.expect"
      "${path}" RESULT_VARIABLE expect_rc OUTPUT_QUIET ERROR_QUIET)
    string(REGEX MATCH "verdict600=([a-z]+)" ignored "${out}")
    set(verdict "${CMAKE_MATCH_1}")
    if(NOT ((verdict STREQUAL "pass" AND expect_rc STREQUAL "0")
        OR (verdict STREQUAL "fail" AND expect_rc STREQUAL "3")))
      message(FATAL_ERROR "${name}: verdict600=${verdict} but --expect boots@600 exits ${expect_rc}")
    endif()
    set(parts fail)
    if(out MATCHES "first_display=([0-9]+) ")
      if(CMAKE_MATCH_1 LESS_EQUAL 600 AND out MATCHES "distinct600=[2-8] "
          AND out MATCHES "fault_frame=(none|600\\+) ")
        set(parts pass)
      endif()
    endif()
    if(NOT verdict STREQUAL parts)
      message(FATAL_ERROR "${name}: verdict600=${verdict} disagrees with its parts: ${out}")
    endif()
    foreach(fact IN LISTS ARGN)
      string(FIND "${out}" "${fact}" at)
      if(at EQUAL -1)
        message(FATAL_ERROR "${name}: expected ${fact} in: ${out}")
      endif()
    endforeach()
    math(EXPR checked "${checked} + 1")
    set(checked "${checked}" PARENT_SCOPE)
    set(diag_last "${out}" PARENT_SCOPE)
  endfunction()
  string(REPEAT v 32768 halt_bytes)
  file(WRITE "${OUT}/halt.sms" "${halt_bytes}")
  set(none "fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none")
  diag("${OUT}/halt.sms" "verdict600=fail" "first_display=none first_nonblank=none first_change=none"
    "distinct600=1 distinct1800=1" "${none}" "vdpmode=none" "pow2=y size=le32k header=none")
  diag("${SEEDS}/di-halt.sms" "verdict600=fail" "first_display=none" "${none}")
  diag("${SEEDS}/in-a-00.sms" "verdict600=fail" "first_nonblank=none" "${none}")
  diag("${SEEDS}/ld-8000.sms" "fault=none dev=none" "where=none" "fault_frame=none")
  diag("${SEEDS}/ed-00.sms" "fault=ed_undefined dev=cpu" "where=cpu fault_frame=0" "vdpmode=none")
  diag("${SEEDS}/static-display.sms" "verdict600=fail" "first_nonblank=none" "distinct600=1"
    "ram=still" "${none}")
  # DI; LD A,$50; OUT ($BF),A; LD A,$81; OUT ($BF),A; HALT: register 1 = $50, the display on with
  # the text bit, so the mode select nibble is 1. The .gg extension selects the native Game Gear,
  # which is the profile that still has no text renderer.
  # DI; XOR A; OUT ($BF),A; LD A,$80; OUT ($BF),A (R0 = 0); LD A,$50; OUT ($BF),A;
  # LD A,$81; OUT ($BF),A (R1 = $50, text); HALT. R0 is written explicitly because the
  # fast-boot hand-off leaves the sourced BIOS table in it.
  string(ASCII 243 175 211 191 62 128 211 191 62 80 211 191 62 129 211 191 118 mode0_code)
  string(REPEAT "v" 1014 mode0_pad)
  file(WRITE "${OUT}/mode0.gg" "${mode0_code}${mode0_pad}")
  diag("${OUT}/mode0.gg" "fault=unsupported_video_mode dev=vdp" "vdpmode=text")
  # The same with register 0 = 0 first (DI; XOR A, which string(ASCII) cannot spell as a zero
  # operand; OUT ($BF),A; LD A,$80; OUT ($BF),A; then register 1 = $48 and HALT): the display on
  # with the multicolour bit, so the mode select nibble is 4, which the fault record names. Again
  # the native Game Gear, the one profile with no multicolour renderer.
  string(ASCII 243 175 211 191 62 128 211 191 62 72 211 191 62 129 211 191 118 mode2_code)
  string(REPEAT "v" 1007 mode2_pad)
  file(WRITE "${OUT}/mode2.gg" "${mode2_code}${mode2_pad}")
  diag("${OUT}/mode2.gg" "fault=unsupported_video_mode dev=vdp" "vdpmode=multicolor")
  # DI; IN A,($01) (undriven on export SMS2); OUT ($C0),A (no device decodes it); LD A,$04 ... OUT
  # ($BF),A writes register 0 = $04 (M4) and LD A,$C0 ... writes register 1 = $C0 (display on, mode
  # 0), so the live nibble is 8; HALT. One undriven read, one undecoded write, display on.
  string(ASCII 243 219 1 211 192 62 4 211 191 62 128 211 191 62 192 211 191 62 129 211 191 118 counts_code)
  string(REPEAT v 1002 counts_pad)
  file(WRITE "${OUT}/counts.sms" "${counts_code}${counts_pad}")
  diag("${OUT}/counts.sms" "open_bus=1 unmapped=1 vdpnib=8 display=on" "fault=none")
  # DI; write register 0 = $02 (M2) then register 1 = $D0 (display on, M1): the mode select nibble
  # is 3, a blocked mode, so the fault records its address. A nested delay loop lets renders run in
  # nibble 3, then XOR A and register 0 = $00, register 1 = $C0 leave the live nibble 0 before HALT:
  # vdpnib must print the fault's 3, not the live 0, so replacing the fault-address branch with the
  # live nibble fails here.
  string(ASCII 243 62 2 211 191 62 128 211 191 62 208 211 191 62 129 211 191 6 52 22 255 14 255 13 32 253 21 32 248 16 244 175 211 191 62 128 211 191 62 192 211 191 62 129 211 191 118 nibble3_code)
  string(REPEAT v 977 nibble3_pad)
  file(WRITE "${OUT}/nibble3.sms" "${nibble3_code}${nibble3_pad}")
  diag("${OUT}/nibble3.sms" "fault=unsupported_video_mode dev=vdp" "vdpnib=3 display=on")
  # DI; three nested delay loops sized past run call 600, then register 1 = $C0 (display on, mode 0)
  # and HALT with no VRAM writes: a display-on picture that never shows, which no earlier fixture
  # produces. The delay never writes a register, so the display turns on after the tick-600 latch.
  string(ASCII 243 6 52 22 255 14 255 13 32 253 21 32 248 16 244 62 192 211 191 62 129 211 191 118 darklate_code)
  string(REPEAT v 1000 darklate_pad)
  file(WRITE "${OUT}/darklate.sms" "${darklate_code}${darklate_pad}")
  diag("${OUT}/darklate.sms" "verdict600=fail" "first_nonblank=none" "display=on")
  if(NOT diag_last MATCHES "first_display=([0-9]+) ")
    message(FATAL_ERROR "darklate: no numeric first_display: ${diag_last}")
  endif()
  set(darklate_first "${CMAKE_MATCH_1}")
  if(NOT darklate_first GREATER 600)
    message(FATAL_ERROR "darklate: the display came on at ${darklate_first}, not after call 600: ${diag_last}")
  endif()
  if(DEFINED FIXTURES)
    diag("${FIXTURES}/boot_to_play.sms" "verdict600=pass" "${none}")
    diag("${FIXTURES}/vdp_lines_192.sms" "verdict600=pass" "${none}")
    diag("${FIXTURES}/mapper_korean.sms" "verdict600=fail" "mapper=korean" "${none}")
    set(want_checked 14)
  endif()
  if(NOT checked EQUAL want_checked)
    message(FATAL_ERROR "diagnose fixture count: ${checked}")
  endif()
  set(halt "${SEEDS}/di-halt.sms")
  foreach(refused IN ITEMS "--frames;5;${halt}" "--bench;5;${halt}" "--probe;${halt}"
      "--expect;x;${halt}" "--hash;${halt}" "--hash-audio;${halt}" "--png;1:x.png;${halt}"
      "--trace;first-fault;${halt}" "--mailbox;${halt}" "--eyes;${halt}" "--input;x;${halt}"
      "--save-dir;x;${halt}" "--save-interval;5;${halt}" "--boot;fast;${halt}" "--bios;x;${halt}" "")
    execute_process(COMMAND ${EMULATOR} "${RUN}" --diagnose ${refused} RESULT_VARIABLE rc
      OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "2" OR NOT err MATCHES "usage" OR NOT out STREQUAL "")
      message(FATAL_ERROR "--diagnose ${refused} must exit 2 and run nothing: ${rc} ${out}${err}")
    endif()
  endforeach()
  return()
endif()
set(diagnose_fixtures)
if(COGMASTER_FIXTURES)
  set(diagnose_fixtures -DFIXTURES=${PROJECT_BINARY_DIR}/fixtures)
endif()
string(REPLACE ";" "$<SEMICOLON>" diagnose_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
# Timeout: 633 s; 2 x 316.11 s (be32), slowest of 1 run, run 43334476928. The be32
# preset now excludes the label nobe32; the value stays until another lane needs one.
cogmaster_add_test(NAME runner.diagnose
  COMMAND ${CMAKE_COMMAND} -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${diagnose_emulator}"
    -DOUT=${PROJECT_BINARY_DIR}/tests/diagnose ${diagnose_fixtures}
    -DSEEDS=${PROJECT_BINARY_DIR}/tests/seeds -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS portable runner nobe32 TIMEOUT 633)
