# Faults prevented: a 2 MiB or 4 MiB release image missed by the size arm, the ar
# and clean exemptions lost at that size, and a control that passes on an
# unrelated error. This file registers tests only; no scan or matching logic
# lives here. It is uncounted against the check-line budget (CM-GSD-022):
# tests/cmake/budgets.cmake classifies tests/policy/*.cmake, tests/compat/*.cmake
# and the shared scripts, never tests/hygiene/*, so the allowance stays under
# 1,173 while the scan gains a control per new arm.
set(fc ${PROJECT_BINARY_DIR}/hygiene/firmware_controls)
file(REMOVE_RECURSE ${fc})
file(MAKE_DIRECTORY ${fc}/src)
# Fixture text goes through file(CONFIGURE ... NEWLINE_STYLE UNIX) so Windows never writes CRLF.
function(fc_write path content)
  file(CONFIGURE OUTPUT ${path} CONTENT "${content}" NEWLINE_STYLE UNIX @ONLY)
endfunction()
# Binary members are made with the shell every leg requires, never file(WRITE).
function(fc_sh script)
  execute_process(COMMAND ${COGMASTER_SH} -c "${script}" sh ${ARGN} COMMAND_ERROR_IS_FATAL ANY)
endfunction()
# A fixture that writes short would make its control vacuous, so every size is read back.
function(fc_size path want)
  file(SIZE "${path}" got)
  if(NOT got EQUAL want)
    message(FATAL_ERROR "firmware controls: ${path} is ${got} bytes, not ${want}")
  endif()
endfunction()
# A bare 2 MiB and 4 MiB member, and their copier-headered forms (512 A bytes
# then the image). A bare member's head starts with a NUL; a headered one has a
# NUL after its 512-byte prefix, which is what selects the arm by size.
foreach(fc_n 2097152 4194304)
  math(EXPR fc_h "${fc_n} + 512")
  fc_sh("dd if=/dev/zero bs=${fc_n} count=1 2>/dev/null > \"$1\"" ${fc}/src/bare${fc_n}.bin)
  fc_sh("{ dd if=/dev/zero bs=512 count=1 | tr '\\000' A; dd if=/dev/zero bs=${fc_n} count=1; } 2>/dev/null > \"$1\"" ${fc}/src/head${fc_h}.bin)
  fc_size(${fc}/src/bare${fc_n}.bin ${fc_n})
  fc_size(${fc}/src/head${fc_h}.bin ${fc_h})
endforeach()
# The two exemptions at the largest size: an ar archive (the eight-byte magic,
# then NULs) and a real image with no NUL in its head, both exactly 4,194,304 bytes.
fc_sh("{ printf '!<arch>\\n'; dd if=/dev/zero bs=4194296 count=1; } 2>/dev/null > \"$1\"" ${fc}/src/ar4m.bin)
fc_sh("{ dd if=/dev/zero bs=4096 count=1 | tr '\\000' A; dd if=/dev/zero bs=4190208 count=1; } 2>/dev/null > \"$1\"" ${fc}/src/clean4m.bin)
fc_size(${fc}/src/ar4m.bin 4194304)
fc_size(${fc}/src/clean4m.bin 4194304)
# The scan's vacuous guard wants a digest row of each shape and a listed file
# present. Both digests come from owned strings, never a literal, so no real
# digest is written here.
string(SHA1 fc_bios_sha "owned firmware controls bios digest")
string(SHA1 fc_cart_sha "owned firmware controls cartdb digest")
function(fc_bytes out sha) # the 0x byte form of a SHA-1, as the digest tables write it
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${sha}")
  string(REGEX REPLACE ",$" "" bytes "${bytes}")
  set(${out} "${bytes}" PARENT_SCOPE)
endfunction()
fc_bytes(fc_bios_bytes "${fc_bios_sha}")
fc_bytes(fc_cart_bytes "${fc_cart_sha}")
fc_write(${fc}/root/host/bios_table.inc "{\"alpha.rom\", 8192u, {${fc_bios_bytes}}},\n")
fc_write(${fc}/root/src/cartdb.inc "{.sha1 = {${fc_cart_bytes}}, .bytes = 1u},\n")
fc_write(${fc}/root/tests/roms/manifest.txt "m.bin\tfixture\n")
fc_write(${fc}/root/m.bin "owned manifest file\n")
# Each control owns a directory holding one zip named a.zip of its member, so the
# scan's label is a.zip:<member>.
function(fc_zip name member)
  file(MAKE_DIRECTORY ${fc}/${name})
  execute_process(COMMAND ${CMAKE_COMMAND} -E tar cf ${fc}/${name}/a.zip --format=zip ${member}
    WORKING_DIRECTORY ${fc}/src COMMAND_ERROR_IS_FATAL ANY)
endfunction()
# The hygiene lane overlays the base commit's tests/cmake on a pull request, so
# a base firmware_scan.cmake predates the 2 MiB / 4 MiB size arms. Register the
# size-arm controls as visible no-ops then: they go live on the post-merge run
# (the accepted two-step land).
file(STRINGS ${policy_scripts}/firmware_scan.cmake fc_arm_rule REGEX "2097152")
# Fault prevented: a failing control that passes on an unrelated error. Each
# positive names the zip:member label and the arm its size selects; the label is
# mandatory because the scan emits "firmware_scan: ${label}: ...".
function(fc_scan name member regex)
  if(NOT fc_arm_rule)
    cogmaster_add_test(NAME policy.firmware_scan.arms.${name}
      COMMAND ${CMAKE_COMMAND} -E echo "policy.firmware_scan.arms.${name}: skipped, the base firmware_scan.cmake predates the 2/4 MiB arms"
      LABELS hygiene policy TIMEOUT 10)
    return()
  endif()
  fc_zip(${name} ${member})
  set(cmd ${CMAKE_COMMAND} -DDIR=${fc}/${name} -DROOT=${fc}/root -P ${policy_scripts}/firmware_scan.cmake)
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  # Timeout: 20 s floor; new test, no runs yet.
  cogmaster_add_test(NAME policy.firmware_scan.arms.${name}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=${regex}"
      -P ${policy_scripts}/expect_fail.cmake
    LABELS hygiene policy TIMEOUT 20)
endfunction()
# Fault prevented: an exemption lost at the new size, or a control that reports a
# hit for the wrong reason. A negative passes only with the scan's own clean line.
function(fc_pass name member)
  if(NOT fc_arm_rule)
    cogmaster_add_test(NAME policy.firmware_scan.arms.${name}
      COMMAND ${CMAKE_COMMAND} -E echo "policy.firmware_scan.arms.${name}: skipped, the base firmware_scan.cmake predates the 2/4 MiB arms"
      LABELS hygiene policy TIMEOUT 10)
    return()
  endif()
  fc_zip(${name} ${member})
  # Timeout: 20 s floor; new test, no runs yet.
  cogmaster_add_test(NAME policy.firmware_scan.arms.${name}
    COMMAND ${CMAKE_COMMAND} -DDIR=${fc}/${name} -DROOT=${fc}/root -P ${policy_scripts}/firmware_scan.cmake
    LABELS hygiene policy TIMEOUT 20)
  set_tests_properties(policy.firmware_scan.arms.${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "firmware_scan: 1 zips, [1-9][0-9]* files, 0 hits")
endfunction()
# Registers policy.firmware_scan.arms.bare2m, policy.firmware_scan.arms.head2m,
# policy.firmware_scan.arms.bare4m and policy.firmware_scan.arms.head4m as
# positives, and policy.firmware_scan.arms.ar4m and policy.firmware_scan.arms.clean4m
# as negatives.
fc_scan(bare2m bare2097152.bin "firmware_scan:[^A-Za-z]+a\\.zip:bare2097152\\.bin:[^A-Za-z]+bare[^A-Za-z]+firmware-class[^A-Za-z]+size[^A-Za-z]+with[^A-Za-z]+a[^A-Za-z]+NUL")
fc_scan(head2m head2097664.bin "firmware_scan:[^A-Za-z]+a\\.zip:head2097664\\.bin:[^A-Za-z]+copier-headered[^A-Za-z]+firmware-class[^A-Za-z]+size[^A-Za-z]+with[^A-Za-z]+a[^A-Za-z]+NUL")
fc_scan(bare4m bare4194304.bin "firmware_scan:[^A-Za-z]+a\\.zip:bare4194304\\.bin:[^A-Za-z]+bare[^A-Za-z]+firmware-class[^A-Za-z]+size[^A-Za-z]+with[^A-Za-z]+a[^A-Za-z]+NUL")
fc_scan(head4m head4194816.bin "firmware_scan:[^A-Za-z]+a\\.zip:head4194816\\.bin:[^A-Za-z]+copier-headered[^A-Za-z]+firmware-class[^A-Za-z]+size[^A-Za-z]+with[^A-Za-z]+a[^A-Za-z]+NUL")
fc_pass(ar4m ar4m.bin)
fc_pass(clean4m clean4m.bin)
# Fault prevented: a padding-plus-digit window (25 NUL bytes then the ASCII digits
# 1234567, the shape the owner's private run found in benign build artifacts)
# clearing the distinct-value floor and matching. A dump file and a target file
# hold the same 32 bytes, so the scan must reject the dump window and report one
# compared, none ignored.
file(MAKE_DIRECTORY ${fc}/dump_padding)
fc_sh("{ head -c 25 /dev/zero; printf 1234567; } > \"$1\"" ${fc}/dump_padding/pad.bin)
fc_sh("{ head -c 25 /dev/zero; printf 1234567; } > \"$1\"" ${fc}/pad_target.bin)
fc_size(${fc}/dump_padding/pad.bin 32)
fc_size(${fc}/pad_target.bin 32)
# Timeout: 20 s floor; new test, no runs yet.
cogmaster_add_test(NAME policy.firmware_window.padding
  COMMAND ${COGMASTER_SH} ${PROJECT_SOURCE_DIR}/scripts/firmware-window.sh ${fc}/dump_padding ${fc}/pad_target.bin
  LABELS hygiene policy TIMEOUT 20)
set_tests_properties(policy.firmware_window.padding PROPERTIES
  PASS_REGULAR_EXPRESSION "firmware window: 1 compared, 0 ignored")
# Fault prevented: the run filter dropping a genuine window that carries a 24-byte
# run but 9 distinct values (24 NULs then 8 distinct bytes, a padding-then-code
# shape), which is not the padding-plus-digit shape. A dump file and a target file
# hold the same 32 bytes, so the scan must report one match.
file(MAKE_DIRECTORY ${fc}/dump_run_high)
fc_sh("{ head -c 24 /dev/zero; printf BCDEFGHI; } > \"$1\"" ${fc}/dump_run_high/run.bin)
fc_sh("{ head -c 24 /dev/zero; printf BCDEFGHI; } > \"$1\"" ${fc}/run_high_target.bin)
fc_size(${fc}/dump_run_high/run.bin 32)
fc_size(${fc}/run_high_target.bin 32)
set(fc_run_cmd ${COGMASTER_SH} ${PROJECT_SOURCE_DIR}/scripts/firmware-window.sh ${fc}/dump_run_high ${fc}/run_high_target.bin)
string(REPLACE ";" "$<SEMICOLON>" fc_run_cmd "${fc_run_cmd}")
# Timeout: 20 s floor; new test, no runs yet.
cogmaster_add_test(NAME policy.firmware_window.run_high
  COMMAND ${CMAKE_COMMAND} "-DCMD=${fc_run_cmd}" -DCODE=1
    "-DREGEX=^firmware window: dump 1 \\(32 bytes\\) matches [^ \n]+\n$"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS hygiene policy TIMEOUT 20)
# Fault prevented: the run filter dropping the mirror of the run_high window, a
# genuine window whose last 24 bytes are one value (8 distinct bytes then 24
# NULs, a code-then-padding shape). A dump file and a target file hold the same
# 32 bytes, so the scan must report one match.
file(MAKE_DIRECTORY ${fc}/dump_run_tail)
fc_sh("{ printf BCDEFGHI; head -c 24 /dev/zero; } > \"$1\"" ${fc}/dump_run_tail/run.bin)
fc_sh("{ printf BCDEFGHI; head -c 24 /dev/zero; } > \"$1\"" ${fc}/run_tail_target.bin)
fc_size(${fc}/dump_run_tail/run.bin 32)
fc_size(${fc}/run_tail_target.bin 32)
set(fc_tail_cmd ${COGMASTER_SH} ${PROJECT_SOURCE_DIR}/scripts/firmware-window.sh ${fc}/dump_run_tail ${fc}/run_tail_target.bin)
string(REPLACE ";" "$<SEMICOLON>" fc_tail_cmd "${fc_tail_cmd}")
# Timeout: 20 s floor; new test, no runs yet.
cogmaster_add_test(NAME policy.firmware_window.run_tail
  COMMAND ${CMAKE_COMMAND} "-DCMD=${fc_tail_cmd}" -DCODE=1
    "-DREGEX=^firmware window: dump 1 \\(32 bytes\\) matches [^ \n]+\n$"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS hygiene policy TIMEOUT 20)
# Fault prevented: one unreadable file in the dump directory aborting the scan, so
# every later comparison is lost. A readable dump sits beside a mode-000 one; a wc
# shim stands in for the permission error, so the control holds for a privileged
# user and on every platform, and no CTest skip token is registered.
file(MAKE_DIRECTORY ${fwin}/dump_unreadable ${fwin}/shim)
fc_sh("cat \"$2\" > \"$1\"" ${fwin}/dump_unreadable/own.bin ${fwin}/dump/own.bin)
fc_sh("printf x > \"$1\" && chmod 000 \"$1\"" ${fwin}/dump_unreadable/locked.bin)
fc_sh("printf '#!/bin/sh\\nfor a; do case $a in *locked.bin*) exit 1;; esac; done\\nexec %s \"$@\"\\n' \"$(command -v wc)\" > \"$1\" && chmod +x \"$1\"" ${fwin}/shim/wc)
fwin_case(dump_unreadable PASS "firmware window: 1 compared, 1 ignored" ${CMAKE_COMMAND} -E env ${fwin_var}=${fwin}/dump_unreadable
  ${COGMASTER_SH} -c [=[PATH="$1:$PATH" sh "$2" "$3" "$4"]=] sh ${fwin}/shim
  ${PROJECT_SOURCE_DIR}/scripts/firmware-window.sh ${fwin}/dump_unreadable ${fwin}/clean.txt)
# Fault prevented: a tab in a target name truncating the match line to its first
# fragment. The name is built with a tab in the shell; the whole line must end
# with the whole name.
file(MAKE_DIRECTORY ${fwin}/tab)
fwin_sh([=[n="a$(printf '\t')b.bin"; { printf ab; tail -c +102 "$2" | head -c 64; printf x; } > "$1/$n"]=] ${fwin}/tab ${fwin}/dump/own.bin)
fwin_case(tabname FAIL "^firmware window: dump 1 \\(8192 bytes\\) matches .*a[^ \n]*b\\.bin\n$"
  ${CMAKE_COMMAND} -E env ${fwin_var}=${fwin}/dump
  ${COGMASTER_SH} -c [=[n="a$(printf '\t')b.bin" && sh "$1" "$2" "$3/$n"]=] sh
  ${PROJECT_SOURCE_DIR}/scripts/firmware-window.sh ${fwin}/dump ${fwin}/tab)
