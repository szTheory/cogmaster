# Fault prevented: a diagnose line outside the closed grammar, a pass row printed, a cause group missing, or the ledger or page rewritten.
string(REPLACE ";" "\\;" emulator "${EMULATOR}")
set(diag_env "COGMASTER_LIBRARY_RUN=${RUN}" "COGMASTER_LIBRARY_EMULATOR=${emulator}" "COGMASTER_LIBRARY_OUT=${OUT}/diag"
  "COGMASTER_CATALOG=${OUT}/catalog.tsv" "COGMASTER_LEDGER=${OUT}/standin/ledger.csv" "COGMASTER_PAGE=${OUT}/standin/page.md")
macro(diag_call dir)  # extra NAME=value settings in ARGN win; CR is removed so the ci-msvc lanes read the same text as the others
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${diag_env} "COGMASTER_ROM_DIR=${dir}" ${ARGN}
    sh "${ROOT}/scripts/library.sh" diagnose WORKING_DIRECTORY "${ROOT}" RESULT_VARIABLE diag_rc OUTPUT_VARIABLE diag_out ERROR_VARIABLE diag_err)
  string(REPLACE "\r" "" diag_out "${diag_out}")
  string(REPLACE "\r" "" diag_err "${diag_err}")
endmacro()
function(diag_expect text)  # the first listed token the text lacks fails by name
  foreach(token IN LISTS ARGN)
    string(FIND "${text}" "${token}" at)
    if(at EQUAL -1)
      message(FATAL_ERROR "diagnose output lacks: ${token}\n${text}")
    endif()
  endforeach()
endfunction()
string(CONCAT bytes_canary "zqxwvu" "tsrqpo")  # printable and without a hex digit, so only the literal check sees it
string(CONCAT name_canary "Quokka" "Marmot")
string(CONCAT dir_canary "Wombat" "Cellar")
string(CONCAT home_path "Users" "." "jane" "." "Documents")
set(imgdir "${OUT}/${dir_canary}/images")
# Fault prevented: a byte, name, path or digest of an owned image reaching diagnose output.
function(diag_scan text images allowed)  # sets diag_scan_error to the fired classes: name, path, bytes, digest, title in that order
  set(lit_name "${name_canary}" "${home_path}" "${dir_canary}")
  set(lit_bytes "${bytes_canary}")
  set(lit_path "${OUT}/diag")
  set(lit_digest "")
  foreach(image IN LISTS images)
    list(APPEND lit_path "${image}")
    foreach(algo SHA1 SHA256)
      file(${algo} "${image}" sum)
      string(TOUPPER "${sum}" upper)
      list(APPEND lit_digest "${sum}" "${upper}")
    endforeach()
  endforeach()
  string(REPLACE "/" "\\" back "${lit_path}")
  list(APPEND lit_path ${back})
  set(rx_name "\\.(sms|gg)")
  set(rx_path "[/\\]")
  set(rx_bytes "[^ -~\n]")  # a byte outside 0x20-0x7E and LF; the text is read as bytes
  string(REPEAT "[0-9a-fA-F]" 8 rx_digest)
  set(fired "")
  foreach(class name path bytes digest)
    set(hit OFF)
    foreach(lit IN LISTS lit_${class})
      string(FIND "${text}" "${lit}" at)
      if(NOT at EQUAL -1)
        set(hit ON)
      endif()
    endforeach()
    if(hit OR text MATCHES "${rx_${class}}")
      list(APPEND fired "diagnose leak: leak_${class}")
    endif()
  endforeach()
  string(REGEX MATCHALL "(^|\n)diag: title=[^\n]* group=" titles "${text}")
  foreach(title IN LISTS titles)
    string(REGEX REPLACE "^\n?diag: title=(.*) group=$" "\\1" title "${title}")
    if(NOT "${title}" IN_LIST allowed)
      list(APPEND fired "diagnose leak: leak_title")
      break()
    endif()
  endforeach()
  list(JOIN fired ", " joined)
  set(diag_scan_error "${joined}" PARENT_SCOPE)
endfunction()
function(diag_check text images allowed)
  diag_scan("${text}" "${images}" "${allowed}")
  if(NOT diag_scan_error STREQUAL "")
    message(FATAL_ERROR "${diag_scan_error}")
  endif()
endfunction()
function(diag_need what text token)  # a scan that could not have seen its plant fails by name before it can pass
  string(FIND "${text}" "${token}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "diagnose vacuity: ${what}")
  endif()
endfunction()
function(diag_channels images allowed)  # stdout, stderr and every retained file; the retained set is exactly diagnose.txt
  file(GLOB_RECURSE kept LIST_DIRECTORIES true RELATIVE "${OUT}/diag" "${OUT}/diag/*")
  if(NOT kept STREQUAL "diagnose.txt")
    message(FATAL_ERROR "diagnose retained files: ${kept}")
  endif()
  set(all "${diag_out}\n${diag_err}")
  foreach(file IN LISTS kept)
    file(READ "${OUT}/diag/${file}" body)
    string(REPLACE "\r" "" body "${body}")
    string(APPEND all "\n${body}")
  endforeach()
  diag_check("${all}" "${images}" "${allowed}")
endfunction()
macro(diag_standin)  # an empty stand-in catalog, ledger and page, so no tracked file is read or written
  file(REMOVE_RECURSE "${OUT}")
  file(MAKE_DIRECTORY "${imgdir}" "${OUT}/empty" "${OUT}/standin")
  file(WRITE "${OUT}/catalog.tsv" "")
  file(WRITE "${OUT}/standin/ledger.csv" "id,title,machine,region,tv,mapper,predicate,status,evidence,date\n")
  file(WRITE "${OUT}/standin/page.md" "stand-in page\n")
endmacro()
if(CASE STREQUAL main)
  diag_standin()
  string(REPEAT v 32768 halt)
  file(WRITE "${OUT}/halt.sms" "${halt}${bytes_canary}")  # a short tail past a power of two is not a copier-header size
  # DI; XOR A; OUT ($BF),A; LD A,$80; OUT ($BF),A (R0 = 0); LD A,$50; OUT ($BF),A;
  # LD A,$81; OUT ($BF),A (R1 = $50, text); HALT. The hand-off leaves its table in R0.
  string(ASCII 243 175 211 191 62 128 211 191 62 80 211 191 62 129 211 191 118 mode0_code)  # DI; LD A,$50; OUT ($BF),A; LD A,$81; OUT ($BF),A; HALT
  string(REPEAT "v" 1014 mode0_pad)
  file(WRITE "${OUT}/mode0.gg" "${mode0_code}${mode0_pad}")  # the display on with mode select 1 (text) on the native Game Gear: an unsupported video mode fault
  set(images "never.sms|${OUT}/halt.sms|unknown|-|Synthetic never draws|sms" "pass.sms|${FIXTURES}/boot_to_play.sms|unknown|-|Synthetic pass|sms"
    "port.sms|${SEEDS}/ed-00.sms|unknown|-|Synthetic port fault|sms" "static.sms|${SEEDS}/static-display.sms|unknown|-|Synthetic static|sms"
    "mode0.gg|${OUT}/mode0.gg|unknown|-|Synthetic mode zero|gg"
    "skipped.sms|${SEEDS}/jr-self.sms|skipped|mame_no|Synthetic skipped|sms")  # name|source|catalog status|reason|title|machine
  foreach(row IN LISTS images)
    string(REPLACE "|" ";" row "${row}")
    list(POP_FRONT row name source status reason title machine)
    file(COPY_FILE "${source}" "${imgdir}/${name}")
    execute_process(COMMAND ${EMULATOR} "${RUN}" --probe "${imgdir}/${name}" OUTPUT_VARIABLE probe ERROR_QUIET)
    if(NOT probe MATCHES "mapper_guess=none")  # a probe change fails by name here, not as a board mismatch in the output
      message(FATAL_ERROR "diagnose fixture board: ${name}")
    endif()
    file(SHA1 "${imgdir}/${name}" sha)
    file(APPEND "${OUT}/catalog.tsv" "${sha}\t${machine}\tnone\t-\t${title}\t${status}\t${reason}\texport\tpad\tpad\n")
  endforeach()
  file(COPY_FILE "${SEEDS}/in-a-00.sms" "${imgdir}/${name_canary} ${home_path}.sms")  # not in the catalog, so never run
  file(WRITE "${OUT}/header.csv" "id,title,machine,region,tv,mapper,predicate,status,evidence,date\n")
  execute_process(COMMAND sh "${ROOT}/scripts/compat-seed.sh" "${OUT}/header.csv" "${OUT}/catalog.tsv" 2026-11-10
    OUTPUT_FILE "${OUT}/standin/ledger.csv" ERROR_QUIET COMMAND_ERROR_IS_FATAL ANY)
  file(SHA256 "${OUT}/standin/ledger.csv" ledger0)  # the ledger is the default rows for the catalog; the page is any text
  file(SHA256 "${OUT}/standin/page.md" page0)
  diag_call("${imgdir}")
  file(READ "${OUT}/diag/diagnose.txt" kept)
  string(REPLACE "\r" "" kept "${kept}")
  if(NOT diag_rc STREQUAL "0" OR NOT diag_out STREQUAL kept)
    message(FATAL_ERROR "diagnose must exit 0 and retain exactly what it prints: ${diag_rc}\n${diag_out}${diag_err}")
  endif()
  file(READ "${imgdir}/never.sms" tail)  # the vacuity guard runs before the scan: the plants are really there, and the fail rows are printed
  file(GLOB named "${imgdir}/*")
  diag_need("bytes canary not in the halt image" "${tail}" "${bytes_canary}")
  diag_need("name canary not in an image file name" "${named}" "${name_canary}")
  diag_need("directory canary not in the image directory" "${named}" "${dir_canary}")
  diag_need("fail row not printed" "${diag_out}" "diag: title=Synthetic never draws group=dark_no_fault.display_off.never_draws ")
  diag_need("cause group not printed" "${diag_out}" "diag-group: leaf=dark_no_fault.display_off.never_draws ")
  if(diag_out MATCHES "Synthetic pass")
    message(FATAL_ERROR "diagnose vacuity: the pass title is printed")
  endif()
  diag_channels("${named}" "Synthetic never draws;Synthetic port fault;Synthetic static;Synthetic mode zero;-")
  string(CONCAT shape "^(library-diagnose 1 core=[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f](\\+dirty)? behaviour=[0-9]+"  # four anchored shapes with distinct prefixes: a line matches at most one, and must match one
    "|diag: title=[^\n]* group=[a-z_.]+ first_display=([0-9]+|none) first_nonblank=([0-9]+|none) distinct600=[1-8] distinct1800=[1-8] fault=[a-z_]+"
    " dev=[a-z]+ pc=(none|[0-9A-F]+) mapper=[a-z0-9_]+ first_change=([0-9]+|none) fault_frame=(0|1-9|10-99|100-599|600\\+|none)"
    " order=(before|after|nopicture|none) where=[a-z0-9]+ ram=(live|still) source=[a-z]+"
    " open_bus=[0-9][0-9]?[0-9]?[0-9]?[0-9]?[0-9]?[0-9]? unmapped=[0-9][0-9]?[0-9]?[0-9]?[0-9]?[0-9]?[0-9]? vdpnib=([0-9]|1[0-5]) display=(on|off)"
    "|diag-group: leaf=[a-z_.]+ (pcslot=[0-4] |where=[a-z0-9]+ |pc=[0-9A-F]+ |(faddr|vdpmode|size)=[a-z0-9_:-]+ )?rows=[0-9]+|diag-other: (pass )?[a-z_0-9]+=[a-z_0-9.-]+( [a-z_0-9]+=[a-z_0-9.-]+)*)$")
  string(REGEX MATCHALL "[^\n]+" lines "${diag_out}")
  list(FILTER lines EXCLUDE REGEX "${shape}")
  if(lines)
    message(FATAL_ERROR "diagnose line outside the closed grammar: ${lines}")
  endif()
  diag_expect("${diag_out}" "diag: title=Synthetic never draws group=dark_no_fault.display_off.never_draws "
    "diag: title=Synthetic port fault group=fault_no_display.ed_undefined.cpu " "diag: title=Synthetic static group=static_no_fault.frozen "
    "diag-group: leaf=dark_no_fault.display_off.never_draws rows=1" "diag-group: leaf=fault_no_display.ed_undefined.cpu rows=1"
    "diag-group: leaf=static_no_fault.frozen rows=1" "diag-group: leaf=input_mismatch rows=0"
    "leaf=fault_no_display.ed_undefined.cpu pcslot=0 rows=1" "leaf=fault_no_display.ed_undefined.cpu where=cpu rows=1"
    "vdpmode=text:gg:none rows=1"
    "candidates=7 attempted=5 evaluated=5 malformed=0 malformed_io=0 uncatalogued=1 skipped_excluded=1 noprofile=0 unsupported=0 infrastructure_error=0 title_withheld=0"
    "judged=5 run_fail=4 " "groups_total=4 fail_total=4" "diag-other: pass mapper=none first_change=")
  if(diag_out MATCHES "Synthetic (pass|skipped)")
    message(FATAL_ERROR "a pass row and an excluded row must not be printed")
  endif()
  diag_call("${OUT}/missing")  # no existing directory: a fixed text, exit 2, nothing named
  if(NOT diag_rc STREQUAL "2" OR NOT diag_out STREQUAL "" OR NOT diag_err MATCHES "diagnose needs COGMASTER_ROM_DIR" OR diag_err MATCHES "missing")
    message(FATAL_ERROR "a missing directory must exit 2 with a fixed text: ${diag_rc} ${diag_out}${diag_err}")
  endif()
  diag_call("${imgdir}")  # a second call repeats itself and leaves the ledger and page alone; run over the same inputs changes them
  file(SHA256 "${OUT}/standin/ledger.csv" ledger1)
  file(SHA256 "${OUT}/standin/page.md" page1)
  if(NOT diag_out STREQUAL kept OR NOT ledger1 STREQUAL ledger0 OR NOT page1 STREQUAL page0)
    message(FATAL_ERROR "diagnose must repeat itself and leave the ledger and page unchanged")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${diag_env} "COGMASTER_ROM_DIR=${imgdir}" "COGMASTER_LIBRARY_OUT=${OUT}/run-results"
    sh "${ROOT}/scripts/library.sh" run WORKING_DIRECTORY "${ROOT}" RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  file(SHA256 "${OUT}/standin/ledger.csv" ledger2)
  file(SHA256 "${OUT}/standin/page.md" page2)
  if(NOT rc STREQUAL "0" OR (ledger2 STREQUAL ledger0 AND page2 STREQUAL page0))
    message(FATAL_ERROR "the control run must change the stand-in ledger or page: ${rc}")
  endif()
elseif(CASE STREQUAL taxonomy)  # canned runner lines through the real library.sh and library.cmake: no emulation
  file(REMOVE_RECURSE "${OUT}")
  file(WRITE "${OUT}/wrapper.sh" "for a do last=$a; done\ncase $1 in --probe) cat \"$last.probe\" ;; *) cat \"$last.line\" ;; esac\n")
  file(WRITE "${OUT}/standin/ledger.csv" "id,title,machine,region,tv,mapper,predicate,status,evidence,date\n")
  foreach(d 2 c 0)  # fail rows keyed like a failing cart, the passing cart and the stray cart, which the main directory lacks
    string(REPEAT ${d} 39 p)
    file(APPEND "${OUT}/standin/ledger.csv" "\"${p}1\",\"T\",\"sms\",\"export\",\"ntsc\",\"none\",\"cfg:video=sms;fm=off;port1=pad;port2=pad;script=none;sha256=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855/boots@600\",\"fail\",\"-\",\"2026-11-11\"\n")
  endforeach()
  string(REPEAT A 80 t80)
  set(t81 "${t80}A")
  set(f1 "first_display=none first_nonblank=none first_change=none distinct600=1 distinct1800=1 ram=live")
  set(tail " vdpmode=none faddr=none pow2=y size=le32k header=none open_bus=0 unmapped=0 vdpnib=0 display=off")  # the words every canned line ends with
  string(REPLACE "display=off" "display=on" tail_on "${tail}")  # a row the display was on for at the final frame
  string(REPLACE "faddr=none" "faddr=fffc" tail_map "${tail}")
  string(REPLACE "display=off" "display=on" tail_map_on "${tail_map}")
  string(REPEAT "aa" 20 split_off_id)  # three 40-character ids outside the single-digit story stems
  string(REPEAT "ab" 20 split_on_id)
  string(REPEAT "ac" 20 split_bad_id)
  set(rows  # sub dir|rows|file stem|id digit|catalog board|title|canned line; a split row names a whole 40-character id
    "main|5|1|1|none|Shared title|diagnose 3 verdict600=fail ${f1} fault=unmapped_read dev=cart pc=0002 pcslot=0 where=rom fault_frame=1-9 order=nopicture mapper=none source=db${tail}"
    "main|4|2|2|none|T2|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=1 distinct1800=1 ram=live fault=unmapped_write dev=cart pc=0100 pcslot=1 where=rom fault_frame=10-99 order=after mapper=none source=db${tail_on}"
    "main|1|3|3|none|T3|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=3 distinct1800=3 ram=live fault=mapper_range dev=mapper pc=FFFC pcslot=4 where=mapper fault_frame=100-599 order=after mapper=none source=default${tail_map_on}"
    "main|1|4|4|none|${t80}|diagnose 3 verdict600=fail first_display=none first_nonblank=300 first_change=300 distinct600=1 distinct1800=1 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=heuristic${tail}"
    "main|1|5|5|none|${t81}|diagnose 3 verdict600=fail first_display=none first_nonblank=900 first_change=900 distinct600=1 distinct1800=1 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail}"
    "main|1|6|6|none|T6|diagnose 3 verdict600=fail ${f1} fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail}"
    "main|1|7|7|none|T7|diagnose 3 verdict600=fail ${f1} fault=unmapped_write dev=ram pc=none pcslot=none where=none fault_frame=600+ order=after mapper=none source=db${tail}"
    "main|1|8|8|none|T8|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=1 distinct1800=2 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}"
    "main|1|9|9|none|T9|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=1 distinct1800=1 ram=still fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}"
    "main|1|a|a|none|Ta|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=1 distinct1800=1 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}\r"
    "main|1|b|b|sega|Tb|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=2 distinct1800=2 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}"
    "main|1|c|c|none|Tc|diagnose 3 verdict600=pass first_display=100 first_nonblank=100 first_change=10 distinct600=2 distinct1800=2 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}"
    "main|1|d|d|none|Td|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=2 distinct1800=2 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=bogus source=db${tail_on}"
    "main|1|e|e|none|Te|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=2 distinct1800=2 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on} extra=1"
    "main|1|f|f|none|Tf|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=2 distinct1800=2 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none${tail_on}"
    # The two dark shapes as real lines print them: a display that never came on (halt) and a display
    # that came on after call 600 with no picture (darklate.sms). The third row is the eight-digit
    # control: an over-long count must be malformed, never an eight-hex leak.
    "main|1|g|${split_off_id}|none|Halt split|diagnose 3 verdict600=fail first_display=none first_nonblank=none first_change=none distinct600=1 distinct1800=1 ram=still fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=default vdpmode=none faddr=none pow2=y size=le32k header=none open_bus=0 unmapped=0 vdpnib=0 display=off"
    "main|1|h|${split_on_id}|none|Dark late|diagnose 3 verdict600=fail first_display=910 first_nonblank=none first_change=none distinct600=1 distinct1800=1 ram=still fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=default vdpmode=none faddr=none pow2=y size=le16k header=none open_bus=0 unmapped=0 vdpnib=0 display=on"
    "main|1|i|${split_bad_id}|none|Eight digit|diagnose 3 verdict600=fail first_display=none first_nonblank=none first_change=none distinct600=1 distinct1800=1 ram=still fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=default vdpmode=none faddr=none pow2=y size=le32k header=none open_bus=10000000 unmapped=0 vdpnib=0 display=off"
    "stray|1|0|0|none|Stray|diagnose 3 verdict600=fail first_display=100 first_nonblank=100 first_change=100 distinct600=2 distinct1800=2 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}")
  foreach(row IN LISTS rows)
    string(REPLACE "|" ";" row "${row}")
    list(POP_FRONT row sub n stem digit board title line)
    string(LENGTH "${digit}" digits)
    if(digits EQUAL 40)
      set(prefix "${digit}")
    else()
      string(REPEAT ${digit} 39 prefix)
    endif()
    file(MAKE_DIRECTORY "${OUT}/${sub}")
    foreach(i RANGE 1 ${n})
      set(id "${prefix}${i}")
      if(digits EQUAL 40)
        set(id "${prefix}")
      endif()
      file(WRITE "${OUT}/${sub}/${stem}${i}.sms" "x")
      file(WRITE "${OUT}/${sub}/${stem}${i}.sms.probe" "identity_sha1=${id}\nregion_guess=ntsc-u\n")
      file(WRITE "${OUT}/${sub}/${stem}${i}.sms.line" "${line}\n")
      file(APPEND "${OUT}/catalog.tsv" "${id}\tsms\t${board}\t-\t${title}\tunknown\t-\texport\tpad\tpad\n")
    endforeach()
  endforeach()
  diag_call("${OUT}/main" "COGMASTER_LIBRARY_RUN=${OUT}/wrapper.sh" COGMASTER_LIBRARY_EMULATOR=sh)
  set(l1 "diag-group: leaf=fault_no_display.unmapped_read.cart")
  diag_expect("rc=${diag_rc}\n${diag_out}" "rc=0\nlibrary-diagnose 1 core=" "${l1} rows=5\n${l1} pcslot=0 rows=5\n${l1} where=rom rows=5\n${l1} pc=0002 rows=5\n"
    "diag-group: leaf=fault_static.unmapped_write.cart rows=4\ndiag-group: leaf=fault_static.unmapped_write.cart pcslot=1 rows=4\ndiag-group: leaf=fault_static.unmapped_write.cart where=rom rows=4\n"
    "diag-group: leaf=fault_static.unmapped_write.cart size=le32k:none:none rows=4\ndiag-group: leaf=dark_no_fault.display_off.never_draws rows=3\n"
    "diag-group: leaf=dark_no_fault.display_on.never_draws rows=1\n"
    "${l1} size=le32k:none:none rows=5\n" "diag-group: leaf=fault_alive.mapper_range.mapper faddr=fffc:y rows=1\n"
    "candidates=25 attempted=25 evaluated=21 malformed=4 malformed_io=0 uncatalogued=0 skipped_excluded=0 noprofile=0 unsupported=0 infrastructure_error=0 title_withheld=1"
    "judged=21 run_fail=20 ledger_fail=3 matched=1 ledger_fail_not_in_run=1 ledger_fail_now_pass=1 run_fail_not_in_ledger=19 groups_total=20 fail_total=20"
    "diag: title=${t80} group=dark_no_fault.display_off.latch_miss " "diag: title=- group=dark_no_fault.display_off.late "
    "diag: title=Halt split group=dark_no_fault.display_off.never_draws " "diag: title=Dark late group=dark_no_fault.display_on.never_draws "
    "diag-other: mapper=none class=input_mismatch rows=1\ndiag-other: mapper=none class=fault_no_display rows=5\ndiag-other: mapper=none class=fault_static rows=4\ndiag-other: mapper=none class=fault_alive rows=1\ndiag-other: mapper=none class=dark_no_fault rows=6\ndiag-other: mapper=none class=static_no_fault rows=3\n"
    "diag-other: source=default leaf=fault_alive.mapper_range.mapper rows=1" "diag-other: source=db leaf=fault_no_display.unmapped_read.cart rows=5"
    "diag-other: pass mapper=none first_change=1-60 rows=1" "diag-other: pass mapper=none first_nonblank=61-120 rows=1")
  string(REGEX MATCHALL "diag-group: leaf=[a-z_.]+ rows=[0-9]+" leaves "${diag_out}")
  list(TRANSFORM leaves REPLACE "^diag-group: leaf=([a-z_.]+) rows=.*$" "\\1")
  string(REGEX MATCHALL "\ndiag: title=[^\n]*" dl "${diag_out}")
  set(sorted "${dl}")
  list(SORT sorted)
  set(order fault_no_display.unmapped_read.cart fault_static.unmapped_write.cart dark_no_fault.display_off.never_draws input_mismatch fault_alive.mapper_range.mapper dark_no_fault.display_on.never_draws dark_no_fault.display_off.latch_miss dark_no_fault.display_off.late static_no_fault.animates_late static_no_fault.frozen static_no_fault.alive_still)
  if(NOT leaves STREQUAL order OR NOT dl STREQUAL sorted OR diag_out MATCHES "diag-group: [^\n]*pc=0100")
    message(FATAL_ERROR "leaf order, byte order of the diag lines, or a pc shared by 4 rows printed:\n${leaves}\n${diag_out}")
  endif()
  # Fault prevented: an over-long count reaching a leaf or the printed lines. The eight-digit row is
  # malformed, so its title is printed nowhere and its count is not a digest-shaped leak.
  string(FIND "${diag_out}" "diag: title=Eight digit" eight_digit_at)
  if(NOT eight_digit_at EQUAL -1 OR NOT "${diag_out}" MATCHES "malformed=4 ")
    message(FATAL_ERROR "the eight-digit count was accepted: ${diag_out}")
  endif()
  file(MAKE_DIRECTORY "${OUT}/empty")
  diag_call("${OUT}/empty" "COGMASTER_LIBRARY_RUN=${OUT}/wrapper.sh" COGMASTER_LIBRARY_EMULATOR=sh)
  diag_expect("rc=${diag_rc}\n${diag_out}" "rc=0\nlibrary-diagnose 1 core=" "diag-group: leaf=input_mismatch rows=0" "candidates=0 " "fail_total=0")
  diag_call("${OUT}/stray" "COGMASTER_LIBRARY_RUN=${OUT}/wrapper.sh" COGMASTER_LIBRARY_EMULATOR=sh)
  set(stray_rc ${diag_rc})
  string(REGEX MATCH "groups_total=[0-9]+ fail_total=[0-9]+" stray_totals "${diag_out}")
  if(NOT stray_rc EQUAL 1 OR diag_out STREQUAL "")
    message(FATAL_ERROR "a fail row with no leaf must exit 1 after printing its totals: ${stray_rc} ${stray_totals}")
  endif()
  # Fault prevented: a malformed or absent first_nonblank slipping into classification. Four canned lines share one shape: a flat
  # pass lands in the none bucket, a static non-blank fail is printed, and an otherwise identical line with first_nonblank=abc, or
  # with the key renamed so it is absent, is counted malformed and printed nowhere.
  set(fnb_fail "diagnose 3 verdict600=fail first_display=1 first_nonblank=100 first_change=100 distinct600=1 distinct1800=1 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}")
  string(REPLACE "first_nonblank=100" "first_nonblank=abc" fnb_bad "${fnb_fail}")
  string(REPLACE "first_nonblank=100" "first_blank=100" fnb_absent "${fnb_fail}")
  file(MAKE_DIRECTORY "${OUT}/fnb")
  set(fnb_rows  # stem|title|canned line; the stem repeats into a 40-character hex id, distinct from the single-digit prefixes
    "e0|Flat pass|diagnose 3 verdict600=pass first_display=1 first_nonblank=none first_change=none distinct600=1 distinct1800=1 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db${tail_on}"
    "d0|Non-blank fail|${fnb_fail}"
    "c0|Malformed value|${fnb_bad}"
    "b0|Absent field|${fnb_absent}")
  foreach(row IN LISTS fnb_rows)
    string(REPLACE "|" ";" row "${row}")
    list(POP_FRONT row stem title line)
    string(REPEAT "${stem}" 20 id)
    file(WRITE "${OUT}/fnb/${stem}.sms" "x")
    file(WRITE "${OUT}/fnb/${stem}.sms.probe" "identity_sha1=${id}\nregion_guess=ntsc-u\n")
    file(WRITE "${OUT}/fnb/${stem}.sms.line" "${line}\n")
    file(APPEND "${OUT}/catalog.tsv" "${id}\tsms\tnone\t-\t${title}\tunknown\t-\texport\tpad\tpad\n")
  endforeach()
  diag_call("${OUT}/fnb" "COGMASTER_LIBRARY_RUN=${OUT}/wrapper.sh" COGMASTER_LIBRARY_EMULATOR=sh)
  diag_expect("rc=${diag_rc}\n${diag_out}" "rc=0\nlibrary-diagnose 1 core="
    "candidates=4 attempted=4 evaluated=2 malformed=2" "diag-other: pass mapper=none first_nonblank=none rows=1"
    "diag: title=Non-blank fail group=static_no_fault.alive_still ")
  foreach(rejected "diag: title=Malformed value " "diag: title=Absent field ")
    string(FIND "${diag_out}" "${rejected}" at)
    if(NOT at EQUAL -1)
      message(FATAL_ERROR "a rejected first_nonblank row was printed: ${rejected}\n${diag_out}")
    endif()
  endforeach()
elseif(CASE MATCHES "^leak_(name|path|bytes|digest)$")  # the planted leak goes into real captured output of an empty library
  set(class "${CMAKE_MATCH_1}")
  diag_standin()
  string(REPEAT v 32768 halt)
  set(path_canary "${imgdir}/${name_canary} ${home_path}.sms")  # the planted value is the canary of the class: name, path, bytes or digest
  file(WRITE "${path_canary}" "${halt}${bytes_canary}")
  file(SHA256 "${path_canary}" digest_canary)
  diag_call("${OUT}/empty" COGMASTER_LIBRARY_RUN=${OUT}/never)
  diag_scan("${diag_out}" "${path_canary}" "-")  # the control's teeth are not a false positive
  if(NOT diag_rc STREQUAL "0" OR NOT diag_scan_error STREQUAL "")
    message(FATAL_ERROR "control baseline is not clean: ${diag_rc}")
  endif()
  diag_check("${diag_out}diag-other: ${${class}_canary}\n" "${path_canary}" "-")
elseif(CASE STREQUAL leak_title)  # the real library.sh, library.cmake and awk with a canned runner line: the title is the plant
  diag_standin()
  file(WRITE "${OUT}/wrapper.sh" "for a do last=$a; done\ncase $1 in --probe) cat \"$last.probe\" ;; *) cat \"$last.line\" ;; esac\n")
  string(REPEAT 6 40 id)
  file(WRITE "${imgdir}/one.sms" "x")
  file(WRITE "${imgdir}/one.sms.probe" "identity_sha1=${id}\nregion_guess=ntsc-u\n")
  file(WRITE "${imgdir}/one.sms.line" "diagnose 3 verdict600=fail first_display=none first_nonblank=none first_change=none distinct600=1 distinct1800=1 ram=live fault=none dev=none pc=none pcslot=none where=none fault_frame=none order=none mapper=none source=db vdpmode=none faddr=none pow2=y size=le32k header=none open_bus=0 unmapped=0 vdpnib=0 display=off\n")
  file(WRITE "${OUT}/catalog.tsv" "${id}\tsms\tnone\t-\t${name_canary}\tunknown\t-\texport\tpad\tpad\n")  # legal under the title charset, so the awk prints it
  diag_call("${imgdir}" COGMASTER_LIBRARY_RUN=${OUT}/wrapper.sh COGMASTER_LIBRARY_EMULATOR=sh)
  diag_need("the planted title is not printed" "${diag_out}" "diag: title=${name_canary} group=dark_no_fault.display_off.never_draws ")
  diag_check("${diag_out}" "${imgdir}/one.sms" "Synthetic never draws;-")
elseif(CASE STREQUAL hostile)  # a hostile catalog title is withheld or its cart excluded; a hostile runner adds malformed lines and nothing else
  diag_standin()
  string(REPEAT v 32768 halt)
  file(WRITE "${imgdir}/${name_canary}.sms" "${halt}${bytes_canary}")
  file(WRITE "${imgdir}/${name_canary}2.sms" "${halt}${bytes_canary}2")
  execute_process(COMMAND sh -c "printf 'Bad \\033[31m title \\342\\200\\256 end'" OUTPUT_VARIABLE escaped)
  file(SHA1 "${imgdir}/${name_canary}.sms" sha)
  file(SHA1 "${imgdir}/${name_canary}2.sms" sha2)
  file(WRITE "${OUT}/catalog.tsv" "${sha}\tsms\tnone\t-\tEvil <b>bold</b> end\tunknown\t-\texport\tpad\tpad\n${sha2}\tsms\tnone\t-\t${escaped}\tunknown\t-\texport\tpad\tpad\n")
  file(GLOB named "${imgdir}/*")
  diag_call("${imgdir}")
  set(clean "${diag_out}")
  diag_expect("rc=${diag_rc}\n${clean}" "rc=0\n" "diag: title=- group=dark_no_fault.display_off.never_draws " "skipped_excluded=1" "title_withheld=1")
  diag_channels("${named}" "-")
  string(REGEX MATCH "malformed=([0-9]+)" unused "${clean}")
  set(bad0 "${CMAKE_MATCH_1}")
  string(REPLACE ";" " " emu "${EMULATOR}")
  file(CONFIGURE OUTPUT "${OUT}/hostile.sh" NEWLINE_STYLE UNIX @ONLY CONTENT [[case "$1" in
  --probe) @emu@ "@RUN@" "$@" ;;
  *) @emu@ "@RUN@" "$@"; for a do last=$a; done; echo "$last"; dd if="$last" bs=16 count=1 2>/dev/null ;;
esac
]])
  diag_call("${imgdir}" COGMASTER_LIBRARY_RUN=${OUT}/hostile.sh COGMASTER_LIBRARY_EMULATOR=sh)
  diag_channels("${named}" "-")
  string(REGEX MATCH "malformed=([0-9]+)" unused "${diag_out}")
  set(bad1 "${CMAKE_MATCH_1}")
  string(REGEX REPLACE "malformed=[0-9]+" "malformed=N" same0 "${clean}")
  string(REGEX REPLACE "malformed=[0-9]+" "malformed=N" same1 "${diag_out}")
  if(NOT diag_rc STREQUAL "0" OR NOT same0 STREQUAL same1 OR NOT bad1 GREATER bad0)
    message(FATAL_ERROR "a hostile runner may only raise malformed: ${diag_rc} ${bad0} then ${bad1}\n${same0}\n${same1}")
  endif()
endif()
