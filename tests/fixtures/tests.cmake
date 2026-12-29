# The assembled fixtures: tests/roms/src/<name>.asm, linked by <name>.link,
# built with the pinned WLA-DX into build/<preset>/fixtures/<name>.sms. The
# images live only in the build tree: they are never committed and never
# packed into a release archive.
#
# Run as a script (cmake -DCASE=<case> ... -P tests.cmake), this file is one
# fixture check; include()d by tests/tests.cmake, it builds and registers them.
if(CMAKE_SCRIPT_MODE_FILE AND CASE STREQUAL "vtable_closed_form")
  # The V counter values one per line over a frame, from the jump intervals of the V counter table
  # (decimal forms of the hex intervals): PAL 192 $00-$F2 and $BA-$FF; PAL 224 $00-$FF, $00-$02 and
  # $CA-$FF; PAL 240 $00-$FF, $00-$0A and $D2-$FF; NTSC 192 $00-$DA and $D5-$FF; NTSC 224 $00-$EA
  # and $E5-$FF. Every constant is recomputed here and compared with the csv row.
  set(vt_192_pal "0-242;186-255")
  set(vt_224_pal "0-255;0-2;202-255")
  set(vt_240_pal "0-255;0-10;210-255")
  set(vt_192_ntsc "0-218;213-255")
  set(vt_224_ntsc "0-234;229-255")
  file(STRINGS "${CSV}" vt_rows)
  set(vt_checked 0)
  foreach(spec IN ITEMS 192:pal 224:pal 240:pal 192:ntsc 224:ntsc)
    string(REPLACE ":" ";" spec "${spec}")
    list(GET spec 0 height)
    list(GET spec 1 tv)
    set(samples "")
    foreach(interval IN LISTS vt_${height}_${tv})
      string(REPLACE "-" ";" ends "${interval}")
      list(GET ends 0 low)
      list(GET ends 1 high)
      foreach(value RANGE ${low} ${high})
        list(APPEND samples ${value})
      endforeach()
    endforeach()
    list(LENGTH samples count)
    set(sum 0)
    set(squares 0)
    set(descents 0)
    set(max 0)
    set(min 255)
    math(EXPR last "${count} - 1")
    foreach(index RANGE 0 ${last})
      math(EXPR next "(${index} + 1) % ${count}")
      list(GET samples ${index} value)
      list(GET samples ${next} after)
      math(EXPR sum "(${sum} + ${value}) % 65536")
      math(EXPR squares "(${squares} + ${value} * ${value}) % 65536")
      if(value GREATER after)
        math(EXPR descents "${descents} + 1")
      endif()
      if(value GREATER max)
        set(max ${value})
      endif()
      if(value LESS min)
        set(min ${value})
      endif()
    endforeach()
    set(want_01 ${count})
    set(want_02 ${sum})
    set(want_03 ${squares})
    set(want_04 ${descents})
    set(want_05 ${max})
    set(want_06 ${min})
    set(want_07 1)
    # The first model has no 224 or 240 height and runs 192 lines, so its rows hold the 192 values.
    set(pairs vdp_vtable_${height}:${tv})
    if(height STREQUAL "192")
      list(APPEND pairs vdp_vtable_224:${tv}-sms1)
    endif()
    foreach(pair IN LISTS pairs)
      string(REPLACE ":" ";" pair "${pair}")
      list(GET pair 0 rom)
      list(GET pair 1 profile)
      foreach(id IN ITEMS 01 02 03 04 05 06 07)
        set(found "")
        foreach(row IN LISTS vt_rows)
          string(REPLACE "," ";" f "${row}")
          list(GET f 0 row_rom)
          list(GET f 1 row_test)
          list(GET f 2 row_profile)
          list(GET f 3 row_hex)
          if(row_rom STREQUAL rom AND row_test MATCHES "^${id}:" AND
              (row_profile STREQUAL profile OR row_profile STREQUAL "*"))
            set(found ${row_hex})
            break()
          endif()
        endforeach()
        if(found STREQUAL "")
          message(FATAL_ERROR "vtable closed form: ${rom} ${profile} ${id} has no csv row")
        endif()
        math(EXPR csv_value "0x${found}")
        if(NOT csv_value EQUAL want_${id})
          math(EXPR computed "${want_${id}}" OUTPUT_FORMAT HEXADECIMAL)
          message(FATAL_ERROR "vtable closed form: ${rom} ${profile} ${id} csv 0x${found} computed ${computed}")
        endif()
        math(EXPR vt_checked "${vt_checked} + 1")
      endforeach()
    endforeach()
  endforeach()
  message(STATUS "vtable closed form: ${vt_checked} csv rows equal the recomputed values")
  return()
endif()
if(CMAKE_SCRIPT_MODE_FILE AND CASE STREQUAL "pause_closed_form")
  # The Pause NMI follows the frame interrupt by (lines - 2 - H) x 684 + 4 master ticks, H the screen
  # height (the frame interrupt is tick 607 of line H, the NMI tick 611 of line lines - 2). The
  # constants below are the cycle counts summed in the header of tests/roms/src/pause_nmi.asm; they
  # are read from that listing and never from a run. The count n lies in
  #   [floor((C - S_LO) / B), floor((C - S_HI) / B)], C = floor(ticks / 3).
  set(pz_body 78)         # the main loop body, in cycles
  set(pz_handler 76)      # the frame handler, from the end of the accept to its return
  set(pz_accept 13)       # the IM 1 accept
  set(pz_wait 59)         # the longest wait before the frame interrupt is taken (at most the body)
  set(pz_first_min 42)    # the first increment ends this long after the resume at the body's start
  set(pz_first_max 61)    # and this long after the resume after LD A,(nn)
  set(pz_longest 16)      # the longest instruction an NMI can wait for
  set(pz_round 1)         # one cycle of tick rounding
  if(pz_wait GREATER pz_body)
    message(FATAL_ERROR "pause closed form: the longest wait ${pz_wait} exceeds the body ${pz_body}")
  endif()
  math(EXPR pz_s_lo "(${pz_wait} + ${pz_round}) + ${pz_accept} + ${pz_handler} + ${pz_first_max} - ${pz_body}")
  math(EXPR pz_s_hi "${pz_accept} + ${pz_handler} + ${pz_first_min} - (${pz_longest} + ${pz_round}) - ${pz_body}")
  file(STRINGS "${CSV}" pz_rows)
  set(pz_checked 0)
  foreach(spec IN ITEMS ntsc:192:46516 ntsc:224:24628 pal:192:81400 pal:224:59512 pal:240:48568)
    string(REPLACE ":" ";" spec "${spec}")
    list(GET spec 0 tv)
    list(GET spec 1 height)
    list(GET spec 2 literal)
    set(lines 262)
    if(tv STREQUAL "pal")
      set(lines 313)
    endif()
    math(EXPR ticks "(${lines} - 2 - ${height}) * 684 + 4")
    if(NOT ticks EQUAL literal)
      message(FATAL_ERROR "pause closed form: ${tv} ${height} ticks ${ticks}, expected ${literal}")
    endif()
    math(EXPR cycles "${ticks} / 3")
    math(EXPR lo "(${cycles} - ${pz_s_lo}) / ${pz_body}")
    math(EXPR hi "(${cycles} - ${pz_s_hi}) / ${pz_body}")
    set(found "")
    foreach(row IN LISTS pz_rows)
      string(REPLACE "," ";" f "${row}")
      list(GET f 0 row_rom)
      list(GET f 1 row_test)
      list(GET f 2 row_profile)
      list(GET f 3 row_hex)
      if(row_rom STREQUAL "pause_nmi_${height}" AND row_test MATCHES "^01:" AND row_profile STREQUAL tv)
        set(found ${row_hex})
      endif()
    endforeach()
    math(EXPR lo_hex "${lo}" OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR hi_hex "${hi}" OUTPUT_FORMAT HEXADECIMAL)
    message(STATUS "pause closed form: ${tv} ${height}: ${ticks} ticks, ${cycles} cycles, n in ${lo}..${hi} (${lo_hex}..${hi_hex})")
    if(NOT found MATCHES "^([0-9A-F]+)-([0-9A-F]+)$")
      message(FATAL_ERROR "pause closed form: pause_nmi_${height} ${tv} 01 has no lo-hi csv row")
    endif()
    math(EXPR csv_lo "0x${CMAKE_MATCH_1}")
    math(EXPR csv_hi "0x${CMAKE_MATCH_2}")
    if(NOT csv_lo EQUAL lo OR NOT csv_hi EQUAL hi)
      message(FATAL_ERROR "pause closed form: pause_nmi_${height} ${tv} 01 csv ${csv_lo}-${csv_hi} computed ${lo}-${hi}")
    endif()
    math(EXPR pz_checked "${pz_checked} + 1")
  endforeach()
  message(STATUS "pause closed form: ${pz_checked} csv rows equal the recomputed bands")
  return()
endif()
if(CMAKE_SCRIPT_MODE_FILE AND CASE STREQUAL "vdp_timing_closed_form")
  # The VDP timing rows recomputed from the documented event ticks and the listing's cycle
  # counts, never from a run. H at tick t is ((t + 32) mod 684), plus 340 above the 592 jump,
  # divided by 4 (SMS-VDP section 4.3). The frame event is tick 607 of line 192 and the line
  # event for line R10 is tick 608 of the line before (4.5 and 4.6); the halted CPU accepts within
  # one instruction of the event, then the accept (13 T), PUSH AF (11 T) and the first IN sample
  # (10 T) put the acceptance read 102 ticks later. The entry read adds the store (13 T), the
  # status read (10 T), BIT (8 T) and the branch (7 T not taken, 12 T taken) before the IN.
  set(vt_line_ticks 684)
  set(vt_h_origin 32)
  set(vt_h_jump 592)
  set(vt_h_skip 340)
  set(vt_frame_tick 607)
  set(vt_line_tick 608)
  set(vt_accept 39)
  set(vt_push 33)
  set(vt_in 30)
  set(vt_wake_hi 69)
  set(vt_store 39)
  set(vt_ack 30)
  set(vt_bit 24)
  set(vt_jr_nt 21)
  set(vt_jr_t 36)
  set(vt_tail 8)
  set(vt_height 192)
  set(vt_lines 262)
  set(vt_v_jump 218)
  set(vt_v_shift 6)
  function(vt_h out tick)
    math(EXPR t "(${tick} + ${vt_h_origin}) % ${vt_line_ticks}")
    if(t GREATER_EQUAL vt_h_jump)
      math(EXPR t "${t} + ${vt_h_skip}")
    endif()
    math(EXPR h "${t} / 4")
    set(${out} ${h} PARENT_SCOPE)
  endfunction()
  function(vt_band lo_var hi_var tick_lo tick_hi)
    set(lo 255)
    set(hi 0)
    foreach(tick RANGE ${tick_lo} ${tick_hi})
      vt_h(h ${tick})
      if(h LESS lo)
        set(lo ${h})
      endif()
      if(h GREATER hi)
        set(hi ${h})
      endif()
    endforeach()
    set(${lo_var} ${lo} PARENT_SCOPE)
    set(${hi_var} ${hi} PARENT_SCOPE)
  endfunction()
  function(vt_hex out value)
    math(EXPR value "${value}" OUTPUT_FORMAT HEXADECIMAL)
    string(REGEX REPLACE "^0x" "" value "${value}")
    string(TOUPPER "${value}" value)
    string(LENGTH "${value}" digits)
    math(EXPR pad "4 - ${digits}")
    string(REPEAT 0 ${pad} zeros)
    set(${out} "${zeros}${value}" PARENT_SCOPE)
  endfunction()
  function(vt_range_hex out lo hi)
    vt_hex(lo_hex ${lo})
    vt_hex(hi_hex ${hi})
    set(${out} "${lo_hex}-${hi_hex}" PARENT_SCOPE)
  endfunction()
  math(EXPR vt_first "${vt_accept} + ${vt_push} + ${vt_in}")
  math(EXPR vt_frame_entry "${vt_store} + ${vt_ack} + ${vt_bit} + ${vt_jr_nt} + ${vt_in}")
  math(EXPR vt_line_entry "${vt_store} + ${vt_ack} + ${vt_bit} + ${vt_jr_t} + ${vt_in}")
  math(EXPR vt_accept_lo "${vt_frame_tick} + ${vt_first}")
  math(EXPR vt_accept_hi "${vt_frame_tick} + ${vt_wake_hi} + ${vt_first}")
  math(EXPR vt_line_accept_lo "${vt_line_tick} + ${vt_first}")
  math(EXPR vt_line_accept_hi "${vt_line_tick} + ${vt_wake_hi} + ${vt_first}")
  math(EXPR vt_entry_lo "${vt_accept_lo} + ${vt_frame_entry}")
  math(EXPR vt_entry_hi "${vt_accept_hi} + ${vt_frame_entry} + ${vt_tail}")
  math(EXPR vt_line_entry_lo "${vt_line_accept_lo} + ${vt_line_entry}")
  math(EXPR vt_line_entry_hi "${vt_line_accept_hi} + ${vt_line_entry} + ${vt_tail}")
  vt_band(h00lo h00hi ${vt_entry_lo} ${vt_entry_hi})
  vt_range_hex(want_00 ${h00lo} ${h00hi})
  vt_band(h01lo h01hi ${vt_line_entry_lo} ${vt_line_entry_hi})
  vt_range_hex(want_01 ${h01lo} ${h01hi})
  vt_band(h03lo h03hi ${vt_accept_lo} ${vt_accept_hi})
  vt_range_hex(want_03 ${h03lo} ${h03hi})
  vt_band(h04lo h04hi ${vt_line_accept_lo} ${vt_line_accept_hi})
  vt_range_hex(want_04 ${h04lo} ${h04hi})
  # The doc-settled rows: the V boundary at line 64, V as the last active line is tested,
  # the latch's one-field delay (the value the latch fixture derives from the pinned frame
  # digests), the SMS2 open-bus pull-up and the NMI's V on line 261.
  vt_hex(want_02 64)
  math(EXPR vt_reload_line "${vt_height} - 1")
  # The counter is tested as that line starts, so the handler reads V equal to it.
  vt_hex(want_05 ${vt_reload_line})
  set(vt_latch_write_field 60)
  set(vt_latch_visible_field 61)
  math(EXPR vt_latch_delay "${vt_latch_visible_field} - ${vt_latch_write_field}")
  vt_hex(want_06 ${vt_latch_delay})
  vt_hex(want_08 255)
  math(EXPR vt_nmi_line "${vt_lines} - 2")
  math(EXPR vt_nmi_vline "${vt_nmi_line} + 1")
  math(EXPR vt_nmi_v "${vt_nmi_vline} - ${vt_v_shift}")
  vt_hex(want_0A ${vt_nmi_v})
  vt_hex(want_0B ${vt_nmi_v})
  # The latch edge: the second capture follows the first by the listing's cycle counts,
  # 1 + 11 + 4 + 7 + 11 + 7 + 10 = 51 T-states = 153 ticks, so the H difference is 38 or 39.
  math(EXPR vt_latch_ticks "(1 + 11 + 4 + 7 + 11 + 7 + 10) * 3")
  math(EXPR vt_latch_lo "${vt_latch_ticks} / 4")
  math(EXPR vt_latch_hi "(${vt_latch_ticks} + 3) / 4")
  vt_range_hex(want_09 ${vt_latch_lo} ${vt_latch_hi})
  # Every profile's rows, not only the SMS2: the same derived values for 00-06
  # and 09, the per-profile 07 and 08 literals, and the invalid rows. The SMS1
  # zoom slot leaves the two 15-px sprites 8 px wide, so 07 is a measured zero;
  # its open-bus read retains the IN operand $3E. The Japanese profile reads the
  # pull-up $FF. The Game Gear measures neither 07 nor 08-0B. Every invalid row
  # must read 0000! and every valid row must equal its recomputation, so a
  # transcription error or a row fitted to the core fails.
  set(want_07 0000)
  set(want_08_sms1 003E)
  set(want_08_pullup 00FF)
  set(want_invalid "0000!")
  set(vt_checked 0)
  set(vt_skipped 0)
  foreach(profile IN ITEMS sms2 sms1 jp gg)
    set(want_08 ${want_08_pullup})
    if(profile STREQUAL "sms1")
      set(want_08 ${want_08_sms1})
    endif()
    file(STRINGS "${CSV}" vt_rows REGEX "^vdp_timing_${profile},")
    if(NOT vt_rows)
      message(FATAL_ERROR "vdp timing closed form: ${CSV} has no vdp_timing_${profile} rows")
    endif()
    foreach(row IN LISTS vt_rows)
      string(REPLACE "," ";" f "${row}")
      list(GET f 1 test)
      list(GET f 3 expected)
      string(SUBSTRING "${test}" 0 2 id)
      set(vt_valid 1)
      if(id STREQUAL "07")
        # The zoom slot rule is measured only on the Master System 1.
        if(NOT profile STREQUAL "sms1")
          set(vt_valid 0)
        endif()
      elseif(profile STREQUAL "gg")
        if(id STREQUAL "08" OR id STREQUAL "09" OR id STREQUAL "0A" OR id STREQUAL "0B")
          set(vt_valid 0)
        endif()
      endif()
      if(id MATCHES "^0[CDEF]$")
        set(vt_valid 0)
      endif()
      if(NOT vt_valid)
        if(NOT expected STREQUAL want_invalid)
          message(FATAL_ERROR "vdp timing closed form: ${profile} ${test} is ${expected}, an invalid record must be 0000!")
        endif()
        math(EXPR vt_skipped "${vt_skipped} + 1")
        continue()
      endif()
      if(expected MATCHES "!$")
        message(FATAL_ERROR "vdp timing closed form: ${profile} ${test} is marked invalid but the profile measures it")
      endif()
      if(NOT DEFINED want_${id})
        message(FATAL_ERROR "vdp timing closed form: row ${profile} ${test} has no recomputation")
      endif()
      if(NOT expected STREQUAL want_${id})
        message(FATAL_ERROR "vdp timing closed form: ${profile} ${test} csv ${expected} computed ${want_${id}}")
      endif()
      math(EXPR vt_checked "${vt_checked} + 1")
    endforeach()
  endforeach()
  message(STATUS "vdp timing closed form: ${vt_checked} rows recomputed, ${vt_skipped} invalid rows checked")
  return()
endif()
if(CMAKE_SCRIPT_MODE_FILE AND CASE STREQUAL "status_closed_form")
  # The five SG-1000 status records recomputed from the documented model and the sprite lists,
  # never from a run (SMS-VDP section 7; MAME 0.289 src/devices/video/tms9928a.cpp at pin
  # 1d7a454ed79e). A line's scan walks the attribute table and stops at the first Y $D0 entry or
  # the fifth Y match; bits 4-0 report one less than the number of entries visited, which is that
  # stop index, while bit 6 is clear. The fifth flag asserts only while the frame flag is clear,
  # and bits 4-0 report its index while bit 6 is set. A frame-end read sees the scan for line 191.
  function(status_scan_stop out ylist line)
    set(matches 0)
    set(index 0)
    foreach(y IN LISTS ylist)
      if("${y}" EQUAL 208)
        set(${out} ${index} PARENT_SCOPE)
        return()
      endif()
      math(EXPR top "${y} + 1")
      math(EXPR bottom "${top} + 8")
      if(line GREATER_EQUAL top AND line LESS bottom)
        math(EXPR matches "${matches} + 1")
        if(matches EQUAL 5)
          set(${out} ${index} PARENT_SCOPE)
          return()
        endif()
      endif()
      math(EXPR index "${index} + 1")
    endforeach()
    set(${out} 31 PARENT_SCOPE)
  endfunction()
  function(status_fifth out ylist line)
    set(matches 0)
    set(index 0)
    foreach(y IN LISTS ylist)
      if("${y}" EQUAL 208)
        break()
      endif()
      math(EXPR top "${y} + 1")
      math(EXPR bottom "${top} + 8")
      if(line GREATER_EQUAL top AND line LESS bottom)
        math(EXPR matches "${matches} + 1")
        if(matches EQUAL 5)
          set(${out} ${index} PARENT_SCOPE)
          return()
        endif()
      endif()
      math(EXPR index "${index} + 1")
    endforeach()
    set(${out} -1 PARENT_SCOPE)
  endfunction()
  function(status_hex out value)
    math(EXPR value "${value}" OUTPUT_FORMAT HEXADECIMAL)
    string(REGEX REPLACE "^0x" "" value "${value}")
    string(TOUPPER "${value}" value)
    string(LENGTH "${value}" digits)
    math(EXPR pad "4 - ${digits}")
    string(REPEAT 0 ${pad} zeros)
    set(${out} "${zeros}${value}" PARENT_SCOPE)
  endfunction()
  # Table A: three sprites on line 40, the end of list at entry 3.
  set(status_a 39 39 39 208)
  # Table B: six sprites on six lines, the end of list at entry 6.
  set(status_b 9 19 29 39 49 59 208)
  # Table D: five sprites on line 40, the end of list at entry 5.
  set(status_d 39 39 39 39 39 208)
  status_scan_stop(a_stop "${status_a}" 191)
  status_scan_stop(b_stop "${status_b}" 191)
  status_scan_stop(d_stop "${status_d}" 191)
  status_fifth(d_fifth "${status_d}" 40)
  # Record 03's fifth match met the frame flag set and was gated, so its low bits are the last
  # entry visited, not the fifth index; record 04's met it clear and latched the index. Record 05
  # runs with the display off, where sprites are disabled and bits 4-0 read 31.
  math(EXPR want_01 "0x80 | ${a_stop}")
  math(EXPR want_02 "0x80 | ${b_stop}")
  math(EXPR want_03 "0x80 | ${d_stop}")
  math(EXPR want_04 "0x80 | 0x40 | ${d_fifth}")
  math(EXPR want_05 "0x80 | 0x1F")
  if(want_03 GREATER_EQUAL 0xC0)
    message(FATAL_ERROR "status closed form: the gated row ${want_03} sets bit 6")
  endif()
  if(NOT want_04 EQUAL 0xC4)
    message(FATAL_ERROR "status closed form: the positive row ${want_04} is not C4")
  endif()
  foreach(id IN ITEMS 01 02 03 04 05)
    status_hex(want_${id} ${want_${id}})
  endforeach()
  file(STRINGS "${CSV}" status_rows REGEX "^status_bits,")
  list(LENGTH status_rows status_count)
  if(NOT status_count EQUAL 5)
    message(FATAL_ERROR "status closed form: ${CSV} has ${status_count} status_bits rows, expected 5")
  endif()
  set(status_checked 0)
  foreach(row IN LISTS status_rows)
    string(REPLACE "," ";" f "${row}")
    list(GET f 1 test)
    list(GET f 3 expected)
    string(SUBSTRING "${test}" 0 2 id)
    if(NOT DEFINED want_${id})
      message(FATAL_ERROR "status closed form: row ${test} has no recomputation")
    endif()
    if(NOT "${expected}" STREQUAL "${want_${id}}")
      message(FATAL_ERROR "status closed form: ${test} csv ${expected} computed ${want_${id}}")
    endif()
    math(EXPR status_checked "${status_checked} + 1")
  endforeach()
  message(STATUS "status closed form: ${status_checked} rows recomputed")
  return()
endif()
if(CMAKE_SCRIPT_MODE_FILE AND CASE STREQUAL "sg_board_pins")
  # Every owned SG-1000 board image's SHA-256 equals its line in tests/built/expected.txt.
  foreach(name IN ITEMS sg_board_castle sg_board_othello sg_board_dahjee_a sg_board_dahjee_b
      sg_board_scan sg_board_tie)
    file(STRINGS "${EXPECTED}" want REGEX "^${name} ")
    if(NOT want MATCHES "^${name} ([0-9a-f]+)$")
      message(FATAL_ERROR "${EXPECTED}: no line '${name} <sha256>'")
    endif()
    set(want ${CMAKE_MATCH_1})
    file(SHA256 "${DIR}/${name}.sg" got)
    if(NOT got STREQUAL want)
      message(FATAL_ERROR "${DIR}/${name}.sg: SHA-256 ${got}, expected ${want}")
    endif()
  endforeach()
  message(STATUS "sg_board pins: six images match ${EXPECTED}")
  return()
endif()
if(CMAKE_SCRIPT_MODE_FILE AND CASE STREQUAL "bios_paged_closed_form")
  # Fault prevented: a bios_paged CSV row tuned to the core instead of derived from the page rule.
  # Every row is recomputed from its record id and the image's page count: the power-on stamps are
  # 0, 1 and 2; page n stamps n in all three slots under ids $10+3n, $11+3n and $12+3n; the $FF
  # mask leaves pages-1; the fixed first-1-KiB marker is $A5. A wrong value, a duplicate id or a
  # missing or extra row fails, so the oracle cannot follow the core.
  file(STRINGS "${CSV}" bp_rows)
  foreach(spec IN ITEMS bios_paged_128:8 bios_paged_256:16)
    string(REPLACE ":" ";" spec "${spec}")
    list(GET spec 0 rom)
    list(GET spec 1 pages)
    math(EXPR want_count "3 + 3 * ${pages} + 2")
    set(count 0)
    set(seen "")
    foreach(row IN LISTS bp_rows)
      string(REPLACE "," ";" f "${row}")
      list(LENGTH f nfields)
      if(nfields LESS 4)
        continue()
      endif()
      list(GET f 0 row_rom)
      if(NOT row_rom STREQUAL rom)
        continue()
      endif()
      list(GET f 1 test)
      list(GET f 3 expected)
      math(EXPR count "${count} + 1")
      string(SUBSTRING "${test}" 0 2 id_hex)
      if(NOT id_hex MATCHES "^[0-9A-F][0-9A-F]$")
        message(FATAL_ERROR "bios_paged closed form: ${rom} row '${test}' has no two-digit hex id")
      endif()
      math(EXPR id "0x${id_hex}")
      if(id IN_LIST seen)
        message(FATAL_ERROR "bios_paged closed form: ${rom} id ${id_hex} appears twice")
      endif()
      list(APPEND seen ${id})
      if(id EQUAL 1)
        set(want 0)
      elseif(id EQUAL 2)
        set(want 1)
      elseif(id EQUAL 3)
        set(want 2)
      elseif(id GREATER_EQUAL 16 AND id LESS_EQUAL 63)
        math(EXPR k "${id} - 16")
        math(EXPR page "${k} / 3")
        math(EXPR slot "${k} % 3")
        if(NOT slot LESS 3)
          message(FATAL_ERROR "bios_paged closed form: ${rom} id ${id_hex} names no slot")
        endif()
        if(NOT page LESS pages)
          message(FATAL_ERROR "bios_paged closed form: ${rom} id ${id_hex} names page ${page} of ${pages}")
        endif()
        set(want ${page})
      elseif(id EQUAL 64)
        math(EXPR want "${pages} - 1")
      elseif(id EQUAL 65)
        set(want 165)
      else()
        message(FATAL_ERROR "bios_paged closed form: ${rom} id ${id_hex} is outside the record set")
      endif()
      math(EXPR got "0x${expected}")
      if(NOT got EQUAL want)
        message(FATAL_ERROR "bios_paged closed form: ${rom} ${test} expects 0x${expected}, the page rule gives ${want}")
      endif()
    endforeach()
    if(NOT count EQUAL want_count)
      message(FATAL_ERROR "bios_paged closed form: ${rom} has ${count} rows, the record set is ${want_count}")
    endif()
    list(LENGTH seen seen_count)
    if(NOT seen_count EQUAL want_count)
      message(FATAL_ERROR "bios_paged closed form: ${rom} has ${seen_count} distinct ids, expected ${want_count}")
    endif()
    message(STATUS "bios_paged closed form: ${rom} ${count} rows equal the page rule")
  endforeach()
  return()
endif()
if(CMAKE_SCRIPT_MODE_FILE)
  # A control nested through expect_fail.cmake receives the emulator list joined
  # with '|' by fixtures_inner_emulator, so the semicolons survive one more list
  # expansion; split it back here. The outer fixtures_emulator is already a list.
  if(DEFINED EMULATOR AND EMULATOR MATCHES "\\|")
    string(REPLACE "|" ";" EMULATOR "${EMULATOR}")
  endif()
  # The image's SHA-256 equals its line in tests/built/expected.txt.
  file(STRINGS "${EXPECTED}" want REGEX "^${NAME} ")
  if(NOT want MATCHES "^${NAME} ([0-9a-f]+)$")
    message(FATAL_ERROR "${EXPECTED}: no line '${NAME} <sha256>'")
  endif()
  set(want ${CMAKE_MATCH_1})
  file(SHA256 "${IMAGE}" got)
  if(NOT got STREQUAL want)
    message(FATAL_ERROR "${IMAGE}: SHA-256 ${got}, expected ${want}")
  endif()
  if(CASE STREQUAL "play")
    set(script "")
    set(oracle_arg "")
    if(INPUT)
      set(script --input ${INPUT})
      set(oracle_arg scripted)
      if(PAD2)
        set(oracle_arg pad2)
      endif()
      if(BOTH)
        set(oracle_arg both)
      endif()
    endif()
    execute_process(COMMAND ${EMULATOR} ${ORACLE} ${IMAGE} ${oracle_arg} RESULT_VARIABLE rc
      OUTPUT_VARIABLE want ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "pixel oracle exit ${rc}: ${err}")
    endif()
    string(STRIP "${want}" want)
    if(WRONG)
      set(want "deliberately-wrong-pixel-digest")
    endif()
    execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --frames 14 --hash ${script}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "${want}")
      message(FATAL_ERROR "native frame mismatch: exit ${rc}, ${out} ${err}")
    endif()
    if(HOST)
      execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} content ${IMAGE} ${want}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "content host exit ${rc}: ${out} ${err}")
      endif()
    endif()
  elseif(CASE STREQUAL "legacy")
    # A Graphics I or II image against the closed-form oracle (legacy.c), for VARIANT on PROFILE
    # (sms1, sms2 or gg_sms, the Game Gear in Master System video mode) after FRAMES frames. The oracle
    # compares every dot through the public API; with RUNNER the runner's --hash must also contain the
    # oracle's digest, so a renderer and the digest it prints are judged by one independent answer.
    # With HOST and MODULE the in-process libretro host plays the same image and hashes its own
    # full field against that digest; host_machine names the profile's machine option.
    # WRONG swaps in a digest that cannot match, so the comparison must refuse it. For the sprite image
    # COMPARE is all (every scenario, on both frames it is on screen, in one run) and SCENARIO names the
    # scenario whose picture the runner hash at FRAMES must equal; the other images leave both unset.
    if(NOT COMPARE)
      set(COMPARE ${FRAMES})
    endif()
    if(PROFILE STREQUAL "sms1")
      set(oracle_profile sms1)
      set(machine sms1)
      set(host_machine sms1)
    elseif(PROFILE STREQUAL "sms2")
      set(oracle_profile sms2)
      set(machine sms)
      set(host_machine sms2)
    elseif(PROFILE STREQUAL "gg_sms")
      set(oracle_profile gg)
      set(machine gg)
      set(host_machine gg)
    elseif(PROFILE STREQUAL "sg")
      set(oracle_profile sg)
      set(machine sg1000)
      set(host_machine sg1000)
    else()
      message(FATAL_ERROR "legacy: unknown PROFILE '${PROFILE}'")
    endif()
    execute_process(COMMAND ${EMULATOR} ${ORACLE} ${IMAGE} ${VARIANT} ${oracle_profile} compare ${COMPARE}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "legacy image mismatch: ${VARIANT} on ${PROFILE}, compare ${COMPARE}, exit ${rc}: ${out}${err}")
    endif()
    if(RUNNER)
      execute_process(COMMAND ${EMULATOR} ${ORACLE} ${IMAGE} ${VARIANT} ${oracle_profile} digest ${SCENARIO}
        RESULT_VARIABLE rc OUTPUT_VARIABLE want ERROR_VARIABLE err)
      string(STRIP "${want}" want)
      if(NOT rc STREQUAL "0" OR NOT want MATCHES "^[0-9a-f]+$")
        message(FATAL_ERROR "legacy oracle digest: exit ${rc}: ${want}${err}")
      endif()
      if(WRONG)
        set(want "deliberately-wrong-pixel-digest")
      endif()
      execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --machine ${machine} --video-mode sms
          --region ntsc-u --frames ${FRAMES} --hash
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0" OR NOT out MATCHES "${want}")
        message(FATAL_ERROR "legacy runner hash mismatch: ${VARIANT} on ${PROFILE}, exit ${rc}, ${out} ${err}")
      endif()
    endif()
    if(HOST)
      # The in-process libretro host plays the same image on the same profile and computes its own
      # full-field SHA-256, which must equal the oracle's digest: one independent answer judges the
      # renderer and the digest both hosts print. The expectation comes out of the oracle here, so
      # no digest is passed in from the registration.
      execute_process(COMMAND ${EMULATOR} ${ORACLE} ${IMAGE} ${VARIANT} ${oracle_profile} digest ${SCENARIO}
        RESULT_VARIABLE rc OUTPUT_VARIABLE want ERROR_VARIABLE err)
      string(STRIP "${want}" want)
      if(NOT rc STREQUAL "0" OR NOT want MATCHES "^[0-9a-f]+$")
        message(FATAL_ERROR "legacy oracle digest: exit ${rc}: ${want}${err}")
      endif()
      execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} frame ${IMAGE} ${FRAMES} ${want} ${host_machine}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "legacy host frame mismatch: ${VARIANT} on ${PROFILE}, exit ${rc}, ${out} ${err}")
      endif()
    endif()
  elseif(CASE STREQUAL "audio")
    # The runner hashes FRAMES frames of the image's sound for MACHINE (sms or gg); the in-process
    # host must deliver the same PCM through each way a frontend registers its audio callbacks.
    execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --machine ${MACHINE} --video-mode ${MACHINE}
        --region ntsc-u --frames ${FRAMES} --hash-audio
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0"
        OR NOT out MATCHES "(^|\n)audio-pcm ${FRAMES} rate 48000 channels [12] samples [0-9]+ peak [0-9]+ clipped [0-9]+ sha256 ([0-9a-f]+)\n")
      message(FATAL_ERROR "--hash-audio ${IMAGE}: exit ${rc}, no audio-pcm line:\n${out}${err}")
    endif()
    execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} audio ${IMAGE} ${FRAMES} ${MACHINE}
        ${CMAKE_MATCH_2}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "audio host exit ${rc}: ${out} ${err}")
    endif()
  elseif(CASE STREQUAL "fm_option")
    # The module's FM option against the runner. The runner's lines are the expectation: the
    # automatic setting on the Japanese console equals the unit attached, off and on override
    # the region, and on with Game Gear content is mapped to automatic so the content loads.
    function(runner_pcm out image machine region)
      execute_process(COMMAND ${EMULATOR} ${RUN} ${image} --machine ${machine} --video-mode ${machine}
          --region ${region} --frames 300 --hash-audio
        RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0" OR NOT text MATCHES "(^|\n)audio-pcm 300 [^\n]* sha256 ([0-9a-f]+)\n")
        message(FATAL_ERROR "--hash-audio ${image}: exit ${rc}, no audio-pcm line:\n${text}${err}")
      endif()
      set(${out} ${CMAKE_MATCH_2} PARENT_SCOPE)
    endfunction()
    function(host_pcm out image machine region fm)
      execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} fm_option ${image} 300 ${machine} ${region} ${fm}
        RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "host ${image} ${machine} ${region} fm ${fm}: exit ${rc}: ${text} ${err}")
      endif()
      string(STRIP "${text}" text)
      set(${out} ${text} PARENT_SCOPE)
    endfunction()
    runner_pcm(japan ${IMAGE} sms ntsc-j)
    runner_pcm(export ${IMAGE} sms ntsc-u)
    runner_pcm(gg ${GG_IMAGE} gg ntsc-u)
    if(japan STREQUAL export)
      message(FATAL_ERROR "the runner's Japanese and export fm_sweep hashes are equal")
    endif()
    host_pcm(got ${IMAGE} sms ntsc-j auto)
    if(NOT got STREQUAL japan)
      message(FATAL_ERROR "fm auto on ntsc-j: ${got}, the runner's Japanese run gives ${japan}")
    endif()
    host_pcm(got ${IMAGE} sms ntsc-j off)
    if(got STREQUAL japan)
      message(FATAL_ERROR "fm off on ntsc-j still gives the Japanese run's hash ${japan}")
    endif()
    host_pcm(got ${IMAGE} sms ntsc-u auto)
    if(NOT got STREQUAL export)
      message(FATAL_ERROR "fm auto on ntsc-u: ${got}, the runner's export run gives ${export}")
    endif()
    host_pcm(got ${IMAGE} sms ntsc-u on)
    if(got STREQUAL export)
      message(FATAL_ERROR "fm on with ntsc-u still gives the export run's hash ${export}")
    endif()
    host_pcm(got ${GG_IMAGE} gg auto on)
    if(NOT got STREQUAL gg)
      message(FATAL_ERROR "fm on with Game Gear content: ${got}, the runner's run gives ${gg}")
    endif()
  elseif(CASE STREQUAL "replay")
    # The library records a run of IMAGE with DEVICE on port 1, once for each region in REGIONS (comma
    # separated), and writes the script it sent to SCRIPT; the runner replays the script and must print the
    # recorder's last-frame hash line. EDIT changes one count of the last record before the replay, for the
    # negative control. The recorder also finishes the run again from a state saved half way and must agree.
    string(REPLACE "," ";" regions "${REGIONS}")
    foreach(region IN LISTS regions)
      execute_process(COMMAND ${EMULATOR} ${RECORDER} record ${IMAGE} ${DEVICE} ${region} ${SCRIPT} ${FRAMES}
        RESULT_VARIABLE rc OUTPUT_VARIABLE recorded ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0" OR NOT recorded MATCHES "^frame ${FRAMES} sha256 [0-9a-f]+\n$")
        message(FATAL_ERROR "replay: recording ${IMAGE} on ${region}: exit ${rc}\n${recorded}${err}")
      endif()
      if(EDIT)
        # The units digit moves by one count (a 9 becomes an 8), so no digit carries.
        file(STRINGS ${SCRIPT} lines)
        list(POP_BACK lines last)
        string(REGEX MATCH "^(.* x1=[+-][0-9][0-9][0-9][0-9])([0-9])(.*)$" unused "${last}")
        set(digit 8)
        if(CMAKE_MATCH_2 LESS 9)
          math(EXPR digit "${CMAKE_MATCH_2} + 1")
        endif()
        list(APPEND lines "${CMAKE_MATCH_1}${digit}${CMAKE_MATCH_3}")
        list(JOIN lines "\n" body)
        file(WRITE ${SCRIPT} "${body}\n")
      endif()
      execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --port1 ${DEVICE} --region ${region}
          --frames ${FRAMES} --input ${SCRIPT} --hash
        RESULT_VARIABLE rc OUTPUT_VARIABLE replayed ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0" OR NOT replayed MATCHES "(^|\n)(frame ${FRAMES} sha256 [0-9a-f]+)\n")
        message(FATAL_ERROR "replay: the runner on ${region}: exit ${rc}\n${replayed}${err}")
      endif()
      set(line "${CMAKE_MATCH_2}")
      string(STRIP "${recorded}" recorded)
      if(NOT line STREQUAL recorded)
        message(FATAL_ERROR "replay: on ${region} the replay's '${line}' differs from the recording '${recorded}'")
      endif()
    endforeach()
  elseif(CASE STREQUAL "image")
    # The runner's probe finds the header checksum good.
    execute_process(COMMAND ${EMULATOR} ${RUN} --probe ${IMAGE} RESULT_VARIABLE rc
      OUTPUT_VARIABLE out ERROR_VARIABLE out)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "(^|\n)checksum_ok=1\n")
      message(FATAL_ERROR "--probe ${IMAGE}: expected exit 0 and checksum_ok=1, got exit ${rc}\n${out}")
    endif()
  elseif(CASE STREQUAL "frame")
    # The core, with no option set, shows the frame the runner shows for IMAGE after 120 runs. WRONG
    # replaces the runner's digest with zeros of its length, for the negative control.
    execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --frames 120 --hash
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "sha256 ([0-9a-f]+)")
      message(FATAL_ERROR "frame: the runner's hash of ${IMAGE}: exit ${rc}\n${out}${err}")
    endif()
    set(digest ${CMAKE_MATCH_1})
    if(WRONG)
      string(LENGTH "${digest}" digits)
      string(REPEAT "0" ${digits} digest)
    endif()
    execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} frame ${IMAGE} 120 ${digest}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "frame digest: the core's frame of ${IMAGE} is not the runner's: exit ${rc}\n${out}${err}")
    endif()
  elseif(CASE STREQUAL "hostile")
    # The hostile guest spins in the legacy span: it fills VRAM with garbage and cycles the
    # legacy mode nibble every frame. The runner's frame cap is the bound, so the run must exit 0
    # after printing its declared frame count's digest; a render loop that hangs fails by timeout.
    set(machine "")
    if(MACHINE)
      set(machine --machine ${MACHINE})
    endif()
    if(VIDEO)
      list(APPEND machine --video-mode ${VIDEO})
    endif()
    if(REGION)
      list(APPEND machine --region ${REGION})
    endif()
    execute_process(COMMAND ${EMULATOR} ${RUN} ${machine} ${IMAGE} --frames 60 --hash
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "(^|\n)frame 60 sha256 [0-9a-f]+\n")
      message(FATAL_ERROR "hostile: ${IMAGE}: exit ${rc}, no frame 60 line\n${out}${err}")
    endif()
  elseif(CASE STREQUAL "host_frame")
    # The runner's frame digest of IMAGE at FRAMES on MACHINE/VIDEO/REGION; the in-process host's
    # frame mode must accept it on HOST_MACHINE, which hashes the same 256x192 SMS field. INPUT,
    # when set, is passed as --input to the runner; PAD, when set, is a held pad byte (base 0)
    # passed to the host, and `-` when unset keeps the positional shape fixed, so the host holds
    # bit 4 (B) or bit 5 (A) on port 0. BOARD, when set, is the board the runner's --probe must
    # name and the board and RAM the host's load must log, so one image is one board in both hosts;
    # WRONG_BOARD substitutes a deliberately wrong name only in the host argument, so the board
    # assertion is proved able to fail. CHECK_RAM, when set, appends `sysram` so the host also
    # checks the Megacart line and the 32 KiB SYSTEM_RAM / empty SAVE_RAM descriptors.
    # Nothing is printed on success. The image pin above is checked by the generic block.
    set(host_input "")
    if(INPUT)
      list(APPEND host_input --input ${INPUT})
    endif()
    if(BOARD)
      execute_process(COMMAND ${EMULATOR} ${RUN} --probe ${IMAGE}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
      if(NOT rc STREQUAL "0" OR NOT out MATCHES "(^|\n)mapper_guess=${BOARD}\n")
        message(FATAL_ERROR "host_frame: --probe ${IMAGE}: expected the board ${BOARD}, got exit ${rc}\n${out}")
      endif()
    endif()
    execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --machine ${MACHINE} --video-mode ${VIDEO}
        --region ${REGION} --frames ${FRAMES} --hash ${host_input}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "(^|\n)frame ${FRAMES} sha256 ([0-9a-f]+)\n")
      message(FATAL_ERROR "host_frame: the runner's hash of ${IMAGE}: exit ${rc}\n${out}${err}")
    endif()
    set(digest ${CMAKE_MATCH_2})
    set(host_pad "-")
    if(PAD)
      set(host_pad ${PAD})
    endif()
    set(host_board "")
    set(host_ram "")
    if(BOARD)
      set(host_board ${BOARD})
      set(host_ram ${RAM})
      if(WRONG_BOARD)
        set(host_board ${WRONG_BOARD})
      endif()
    endif()
    set(host_sysram "")
    if(CHECK_RAM)
      set(host_sysram sysram)
    endif()
    execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} frame ${IMAGE} ${FRAMES} ${digest} ${HOST_MACHINE} ${host_pad} ${host_board} ${host_ram} ${host_sysram}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "frame digest: the core's frame of ${IMAGE} is not the runner's: exit ${rc}\n${out}${err}")
    endif()
  elseif(CASE STREQUAL "menu")
    # The two-entry Megacart menu: button 1 selects block 0 and button 2 block
    # 64. Each selection's runner digest must equal its pin (PIN0, PIN64). The
    # not-blank guard runs the block-0 selection against BOOT_PIN through
    # expect_fail wrapping check_hash, so a display-off menu that equals the
    # boot field fails; the wrong-selection control runs block 64 against PIN0
    # the same way, so a menu that draws the wrong block fails.
    get_filename_component(menu_cmake_dir "${CMAKE_CURRENT_LIST_DIR}/../cmake" ABSOLUTE)
    set(menu_check_hash ${menu_cmake_dir}/check_hash.cmake)
    set(menu_expect_fail ${menu_cmake_dir}/expect_fail.cmake)
    foreach(sel IN ITEMS 0 64)
      if(sel STREQUAL "0")
        set(menu_input ${INPUT0})
        set(menu_pin ${PIN0})
      else()
        set(menu_input ${INPUT64})
        set(menu_pin ${PIN64})
      endif()
      set(menu_run ${EMULATOR} ${RUN} ${IMAGE} --machine sc3000 --video-mode sms
        --region ntsc-u --frames ${FRAMES} --input ${menu_input} --hash)
      execute_process(COMMAND ${CMAKE_COMMAND} "-DCMD=${menu_run}" -DEXPECTED=${menu_pin}
          -P ${menu_check_hash}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "menu: selection ${sel} does not match its pin: exit ${rc}\n${out}${err}")
      endif()
      set(menu_run_${sel} "${menu_run}")
    endforeach()
    # Not-blank guard: block 0 must differ from the boot-frame pin.
    string(REPLACE ";" "\\;" menu_inner "${menu_run_0}")
    set(menu_check ${CMAKE_COMMAND} "-DCMD=${menu_inner}" -DEXPECTED=${BOOT_PIN}
      -P ${menu_check_hash})
    execute_process(COMMAND ${CMAKE_COMMAND} "-DCMD=${menu_check}" -DCODE=1 "-DREGEX=hash mismatch"
        -P ${menu_expect_fail}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "menu: the block-0 frame equals the boot-frame pin (a display-off menu passed): exit ${rc}\n${out}${err}")
    endif()
    # Wrong-selection control: block 64 must differ from block 0's pin.
    string(REPLACE ";" "\\;" menu_inner "${menu_run_64}")
    set(menu_check ${CMAKE_COMMAND} "-DCMD=${menu_inner}" -DEXPECTED=${PIN0}
      -P ${menu_check_hash})
    execute_process(COMMAND ${CMAKE_COMMAND} "-DCMD=${menu_check}" -DCODE=1 "-DREGEX=hash mismatch"
        -P ${menu_expect_fail}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "menu: block 64 was accepted against block 0's pin: exit ${rc}\n${out}${err}")
    endif()
    message(STATUS "menu: both selections pinned, blank guard and wrong-selection control refused")
  elseif(CASE STREQUAL "menu_single")
    # One menu path pinned by a frame hash: a held-button run must equal PIN, and a
    # released-button control must fail naming the hash, so a display-off menu that
    # equals the boot field cannot pass. MACHINE defaults to sms.
    get_filename_component(menu_cmake_dir "${CMAKE_CURRENT_LIST_DIR}/../cmake" ABSOLUTE)
    set(menu_check_hash ${menu_cmake_dir}/check_hash.cmake)
    set(menu_expect_fail ${menu_cmake_dir}/expect_fail.cmake)
    set(menu_machine sms)
    if(MACHINE)
      set(menu_machine ${MACHINE})
    endif()
    set(menu_run ${EMULATOR} ${RUN} ${IMAGE} --machine ${menu_machine} --video-mode sms
      --region ntsc-u --frames ${FRAMES} --input ${INPUT} --hash)
    execute_process(COMMAND ${CMAKE_COMMAND} "-DCMD=${menu_run}" -DEXPECTED=${PIN}
        -P ${menu_check_hash}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "menu_single: the held-button frame does not match its pin: exit ${rc}\n${out}${err}")
    endif()
    # Released-button control: the same image with the button released must differ
    # from the pin, so check_hash fails naming the hash.
    set(control_run ${EMULATOR} ${RUN} ${IMAGE} --machine ${menu_machine} --video-mode sms
      --region ntsc-u --frames ${FRAMES} --input ${INPUT_RELEASED} --hash)
    string(REPLACE ";" "\\;" control_inner "${control_run}")
    set(control_check ${CMAKE_COMMAND} "-DCMD=${control_inner}" -DEXPECTED=${PIN}
      -P ${menu_check_hash})
    execute_process(COMMAND ${CMAKE_COMMAND} "-DCMD=${control_check}" -DCODE=1 "-DREGEX=hash mismatch"
        -P ${menu_expect_fail}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "menu_single: the released-button control did not fail naming the hash: exit ${rc}\n${out}${err}")
    endif()
    message(STATUS "menu_single: held-button frame pinned, released-button control refused")
  elseif(CASE STREQUAL "probe")
    # The runner's probe finds each board in BOARDS (comma separated) by the scan: board_source is
    # SOURCE (default heuristic), the board is named for the image, and no ROM header was read. An
    # entry may be name:file, so an image whose name differs from its file (the .bin Janggun body)
    # is probed too; a bare name means mapper_<name>.sms.
    if(NOT SOURCE)
      set(SOURCE heuristic)
    endif()
    string(REPLACE "," ";" boards "${BOARDS}")
    foreach(board IN LISTS boards)
      string(REPLACE ":" ";" parts "${board}")
      list(GET parts 0 board_name)
      list(LENGTH parts part_count)
      if(part_count GREATER 1)
        list(GET parts 1 board_file)
      else()
        set(board_file mapper_${board_name}.sms)
      endif()
      execute_process(COMMAND ${EMULATOR} ${RUN} --probe ${DIR}/${board_file}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "korean_probe: --probe ${board_name}: exit ${rc}\n${err}")
      endif()
      if(NOT out MATCHES "(^|\n)board_source=${SOURCE}\n")
        message(FATAL_ERROR "korean_probe: board_source of ${board_name} is not ${SOURCE}\n${out}")
      endif()
      if(NOT out MATCHES "(^|\n)mapper_guess=${board_name}\n" OR NOT out MATCHES "(^|\n)header_magic=0\n")
        message(FATAL_ERROR "korean_probe: ${board_name} is not found by the scan with no header\n${out}")
      endif()
    endforeach()
  elseif(CASE STREQUAL "mailbox")
    # The runner prints the image's mailbox, at most FRAMES frames in, into
    # OUT; mailbox.cmake (JUDGE) then judges it against CSV for PROFILE.
    # MACHINE and REGION, when set, are passed as --machine and --region: an
    # image with no header, or a profile other than the default.
    # BIOS, when set, is a BIOS-only run: --boot bios --bios BIOS replaces the
    # positional image, so a no-cartridge boot reports through the same mailbox.
    # CART, when set beside BIOS, boots that cartridge through the BIOS, so a
    # license-screen hand-off reports through the same mailbox.
    set(machine "")
    if(MACHINE)
      set(machine --machine ${MACHINE})
    endif()
    if(BIOS)
      set(content --boot bios --bios ${BIOS})
      set(content_label ${BIOS})
      if(CART)
        set(content ${CART} --boot bios --bios ${BIOS})
        set(content_label ${CART})
      endif()
    else()
      set(content ${IMAGE})
      set(content_label ${IMAGE})
    endif()
    if(REGION)
      list(APPEND machine --region ${REGION})
    endif()
    if(VIDEO)
      list(APPEND machine --video-mode ${VIDEO})
    endif()
    if(INPUT)
      list(APPEND machine --input ${INPUT})
    endif()
    if(PORT1)
      list(APPEND machine --port1 ${PORT1})
    endif()
    if(PORT2)
      list(APPEND machine --port2 ${PORT2})
    endif()
    # SAVE_DIR, when set, names a directory passed as --save-dir. A board whose
    # persistence is NONE must leave no save file behind: the directory is
    # cleaned first, so the check is about this run and not a stale file.
    set(save_dir "")
    if(SAVE_DIR)
      file(REMOVE_RECURSE "${SAVE_DIR}")
      file(MAKE_DIRECTORY "${SAVE_DIR}")
      set(save_dir --save-dir ${SAVE_DIR})
    endif()
    execute_process(COMMAND ${EMULATOR} ${RUN} ${machine} ${save_dir} ${content} --frames ${FRAMES} --mailbox
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "--mailbox ${content_label}: exit ${rc}\n${err}")
    endif()
    if(SAVE_DIR AND EXISTS "${SAVE_DIR}/${NAME}.srm")
      message(FATAL_ERROR "--mailbox ${content_label}: a NONE-persistence board wrote ${SAVE_DIR}/${NAME}.srm")
    endif()
    file(WRITE "${OUT}" "${out}")
    # ROM, when set, names the CSV rows of an image built from another
    # fixture's source.
    if(NOT ROM)
      set(ROM ${NAME})
    endif()
    include(${JUDGE})
  elseif(CASE STREQUAL "eyes")
    # The runner counts the eye the core reports for each of FRAMES frames of IMAGE and prints one line;
    # its counts must equal the WANT_ values (the table's counts) and the image's mailbox, read from a
    # second run, must sit inside its rows. MACHINE and REGION, when set, choose the profile.
    set(machine "")
    if(MACHINE)
      set(machine --machine ${MACHINE})
    endif()
    if(REGION)
      list(APPEND machine --region ${REGION})
    endif()
    execute_process(COMMAND ${EMULATOR} ${RUN} ${machine} ${IMAGE} --frames ${FRAMES} --eyes
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "(^|\n)eyes frames=${FRAMES} none=([0-9]+) left=([0-9]+) right=([0-9]+) flips=([0-9]+) last=([a-z]+)\n")
      message(FATAL_ERROR "--eyes ${IMAGE}: exit ${rc}, no eyes line\n${out}${err}")
    endif()
    set(got_none ${CMAKE_MATCH_2})
    set(got_left ${CMAKE_MATCH_3})
    set(got_right ${CMAKE_MATCH_4})
    set(got_flips ${CMAKE_MATCH_5})
    set(got_last ${CMAKE_MATCH_6})
    foreach(key IN ITEMS none left right flips last)
      if(NOT got_${key} STREQUAL WANT_${key})
        message(FATAL_ERROR "eyes: ${key}=${got_${key}}, expected ${WANT_${key}}\n${out}")
      endif()
    endforeach()
    execute_process(COMMAND ${EMULATOR} ${RUN} ${machine} ${IMAGE} --frames 120 --mailbox
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "--mailbox ${IMAGE}: exit ${rc}\n${err}")
    endif()
    file(WRITE "${OUT}" "${out}")
    set(ROM ${NAME})
    include(${JUDGE})
  elseif(CASE STREQUAL "eyes_hash")
    # The last frame's hash is the same with and without the eye report: the report changes no pixel.
    execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --frames ${FRAMES} --hash
      RESULT_VARIABLE rc OUTPUT_VARIABLE plain ERROR_VARIABLE err)
    execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --frames ${FRAMES} --hash --eyes
      RESULT_VARIABLE rc_eyes OUTPUT_VARIABLE with_eyes ERROR_VARIABLE err_eyes)
    if(NOT rc STREQUAL "0" OR NOT rc_eyes STREQUAL "0" OR NOT plain MATCHES "(^|\n)frame ${FRAMES} sha256 ([0-9a-f]+)\n")
      message(FATAL_ERROR "eyes_hash: exit ${rc} and ${rc_eyes}\n${plain}${err}${err_eyes}")
    endif()
    set(plain_hash ${CMAKE_MATCH_2})
    if(NOT with_eyes MATCHES "(^|\n)frame ${FRAMES} sha256 ${plain_hash}\n" OR NOT with_eyes MATCHES "(^|\n)eyes frames=")
      message(FATAL_ERROR "eyes_hash: the hash ${plain_hash} changes with --eyes\n${with_eyes}")
    endif()
  elseif(CASE STREQUAL "bios_boot")
    # One frame (K = 1) is inside the BIOS phase of the owned image: it paints a visible backdrop and waits about
    # two frames before its hand-off, so the picture differs from the black fast-boot frame. Frame N of a BIOS run
    # is not frame N of a fast run; that is what is being shown here, not a fault.
    set(K 1)
    function(frame_hash hash_var err_var)
      execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} ${ARGN}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0" OR NOT out MATCHES "^frame ${K} sha256 ([0-9a-f]+)\n$")
        message(FATAL_ERROR "cogmaster-run ${ARGN}: expected exit 0 and one hash line, got exit ${rc}\n${out}${err}")
      endif()
      set(${hash_var} ${CMAKE_MATCH_1} PARENT_SCOPE)
      set(${err_var} "${err}" PARENT_SCOPE)
    endfunction()
    # The digest the runner prints is the file's own SHA-1: CMake computes it independently of the core.
    function(expect_note note path)
      string(REPEAT "[0-9a-f]" 40 h40)
      if(NOT note MATCHES "BIOS not recognised [(]sha1 (${h40})[)]")
        message(FATAL_ERROR "the BIOS note is missing or malformed:\n${note}")
      endif()
      set(printed ${CMAKE_MATCH_1})
      file(SHA1 "${path}" want)
      if(NOT printed STREQUAL want)
        message(FATAL_ERROR "the note's digest ${printed} is not the file's SHA-1 ${want}")
      endif()
      string(FIND "${note}" "${path}" at)
      if(NOT at EQUAL -1)
        message(FATAL_ERROR "the BIOS note holds the path of the file:\n${note}")
      endif()
      set(digest ${printed} PARENT_SCOPE)
    endfunction()
    frame_hash(fast_plain ignored --frames ${K} --hash)
    frame_hash(fast_named ignored --frames ${K} --hash --boot fast)
    frame_hash(bios_first first_note --frames ${K} --hash --boot bios --bios ${BIOS})
    frame_hash(bios_again again_note --frames ${K} --hash --bios ${BIOS} --boot bios)
    if(NOT bios_first STREQUAL bios_again)
      message(FATAL_ERROR "two BIOS runs differ: ${bios_first} and ${bios_again}")
    endif()
    if(NOT fast_plain STREQUAL fast_named)
      message(FATAL_ERROR "--boot fast changed the hash: ${fast_plain} and ${fast_named}")
    endif()
    if(bios_first STREQUAL fast_plain)
      message(FATAL_ERROR "the BIOS run and the fast run hash alike at frame ${K}: ${bios_first}")
    endif()
    expect_note("${first_note}" "${BIOS}")
    set(first_digest ${digest})
    # A second owned file of 8192 bytes: the run prints its own digest, not a constant and not the first's.
    string(REPEAT "b" 8191 body)
    file(MAKE_DIRECTORY "${OUT}")
    file(CONFIGURE OUTPUT "${OUT}/other.bin" CONTENT "${body}" NEWLINE_STYLE UNIX @ONLY)
    file(SIZE "${OUT}/other.bin" size)
    if(NOT size EQUAL 8192)
      message(FATAL_ERROR "${OUT}/other.bin: wanted 8192 bytes, got ${size}")
    endif()
    frame_hash(ignored other_note --frames ${K} --hash --boot bios --bios ${OUT}/other.bin)
    expect_note("${other_note}" "${OUT}/other.bin")
    if(digest STREQUAL first_digest)
      message(FATAL_ERROR "two different files print the same digest ${digest}")
    endif()
  elseif(CASE STREQUAL "page_control")
    # The lane hash file's two pinned rows for this image must exist and differ, and the
    # page-1 run compared with the pinned page-2 digest must fail with "hash mismatch", so a
    # duplicated, absent or swapped page pin cannot pass. PROFILE, MACHINE, VIDEO, REGION and
    # EXT default to the Master System 2, so the profile that registers the control names its
    # own hash-row label, machine and image extension.
    if(NOT PROFILE)
      set(PROFILE sms2)
    endif()
    if(NOT MACHINE)
      set(MACHINE sms)
    endif()
    if(NOT VIDEO)
      set(VIDEO sms)
    endif()
    if(NOT REGION)
      set(REGION ntsc-u)
    endif()
    if(NOT EXT)
      set(EXT sms)
    endif()
    file(STRINGS "${HASHES}" page_rows REGEX "^playing ${NAME}[.]${EXT} ")
    set(page0 "")
    set(page1 "")
    foreach(row IN LISTS page_rows)
      if(row MATCHES "^playing ${NAME}[.]${EXT} ${PROFILE} ${REGION} page0 frame 100 sha256 ([0-9a-f]+)$")
        set(page0 ${CMAKE_MATCH_1})
      elseif(row MATCHES "^playing ${NAME}[.]${EXT} ${PROFILE} ${REGION} page1 frame 400 sha256 ([0-9a-f]+)$")
        set(page1 ${CMAKE_MATCH_1})
      endif()
    endforeach()
    if(page0 STREQUAL "" OR page1 STREQUAL "")
      message(FATAL_ERROR "page control: ${HASHES} has no page0/page1 pin for ${NAME} (${PROFILE})")
    endif()
    if(page0 STREQUAL page1)
      message(FATAL_ERROR "page control: page0 and page1 are the same digest ${page0}")
    endif()
    set(run_cmd ${EMULATOR} ${RUN} ${IMAGE} --machine ${MACHINE} --video-mode ${VIDEO}
      --region ${REGION} --frames 100 --hash)
    string(REPLACE ";" "\\;" run_cmd "${run_cmd}")
    execute_process(COMMAND ${CMAKE_COMMAND} -DCMD=${run_cmd} -DEXPECTED=${page1} -P ${CHECK}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
    if(NOT rc STREQUAL "1" OR NOT out MATCHES "hash mismatch")
      message(FATAL_ERROR "page control: the page-1 run against the page-2 pin: exit ${rc}\n${out}")
    endif()
    # Fault prevented: a page row that scrolls out of the Game Gear LCD window. The
    # 256x192 field pins above cannot see the window, so the native 160x144 crop is
    # compared with committed digests at frames 100 and 400: a page one row higher
    # loses record 00 (page 1) or 0A (page 2) and changes the crop. The two crops
    # must differ, so a frozen or duplicated page cannot pass.
    if(CROP0 AND CROP1)
      function(page_crop result frames)
        execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --machine gg --video-mode gg
            --region ntsc-u --frames ${frames} --hash
          RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE err)
        if(NOT rc STREQUAL "0" OR NOT text MATCHES "frame ${frames} sha256 ([0-9a-f]+)")
          message(FATAL_ERROR "page control: native crop at ${frames} frames: exit ${rc}\n${text}${err}")
        endif()
        set(${result} ${CMAKE_MATCH_1} PARENT_SCOPE)
      endfunction()
      page_crop(crop0 100)
      page_crop(crop1 400)
      if(NOT crop0 STREQUAL CROP0)
        message(FATAL_ERROR "page control: native crop at frame 100 is ${crop0}, pinned ${CROP0}")
      endif()
      if(NOT crop1 STREQUAL CROP1)
        message(FATAL_ERROR "page control: native crop at frame 400 is ${crop1}, pinned ${CROP1}")
      endif()
      if(crop0 STREQUAL crop1)
        message(FATAL_ERROR "page control: the two pages have the same native crop ${crop0}")
      endif()
    endif()
  elseif(CASE STREQUAL "latch")
    # The record-06 frame relationship. The image writes R9=8 at line 100 of frame 60 and
    # restores R9=0 at line 0 of frame 61; the field latch at tick 600 of line 261 sits
    # between them. A per-field latch leaves frame 60 equal to frame 59, scrolls frame 61 one
    # tile row and returns frame 62 to the frame-59 picture; a per-line or immediate write
    # would move frame 60 and fail the hold. The control build writes in the vblank before
    # the latch, so its scroll reaches frame 60; the early expectation requires that, so the
    # hold pin is not frozen. The hold derives the one-field delay from the observed frames
    # and requires the CSV row to equal it.
    foreach(var NAME IMAGE MACHINE VIDEO REGION BASE SCROLLED EXPECT CSV)
      if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "latch: -D${var} is required")
      endif()
    endforeach()
    function(latch_frame result frames)
      execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --machine ${MACHINE}
          --video-mode ${VIDEO} --region ${REGION} --frames ${frames} --hash
        RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0" OR NOT text MATCHES "^frame ${frames} sha256 ([0-9a-f]+)\n$")
        message(FATAL_ERROR "latch: ${NAME} at ${frames} frames: exit ${rc}\n${text}${err}")
      endif()
      set(${result} ${CMAKE_MATCH_1} PARENT_SCOPE)
    endfunction()
    latch_frame(f59 59)
    latch_frame(f60 60)
    latch_frame(f61 61)
    latch_frame(f62 62)
    if(EXPECT STREQUAL "hold")
      if(NOT f59 STREQUAL BASE)
        message(FATAL_ERROR "latch: ${NAME} frame 59 is ${f59}, not the baseline ${BASE}")
      endif()
      if(NOT f60 STREQUAL BASE)
        message(FATAL_ERROR "latch: ${NAME} frame 60 is ${f60}, not the baseline ${BASE}")
      endif()
      if(NOT f61 STREQUAL SCROLLED)
        message(FATAL_ERROR "latch: ${NAME} frame 61 is ${f61}, not the pinned scrolled ${SCROLLED}")
      endif()
      if(NOT f62 STREQUAL BASE)
        message(FATAL_ERROR "latch: ${NAME} frame 62 is ${f62}, not the baseline ${BASE}")
      endif()
      if(BASE STREQUAL SCROLLED)
        message(FATAL_ERROR "latch: ${NAME} baseline and scrolled pins are the same digest ${BASE}")
      endif()
      set(visible "")
      if(NOT f59 STREQUAL BASE)
        set(visible 59)
      elseif(NOT f60 STREQUAL BASE)
        set(visible 60)
      elseif(NOT f61 STREQUAL BASE)
        set(visible 61)
      elseif(NOT f62 STREQUAL BASE)
        set(visible 62)
      endif()
      if(NOT visible STREQUAL "61")
        message(FATAL_ERROR "latch: ${NAME} the visible scroll is at frame '${visible}', not frame 61")
      endif()
      math(EXPR delay "${visible} - 60")
      math(EXPR delay_hex "${delay}" OUTPUT_FORMAT HEXADECIMAL)
      string(REGEX REPLACE "^0x" "" delay_hex "${delay_hex}")
      string(TOUPPER "${delay_hex}" delay_hex)
      string(LENGTH "${delay_hex}" digits)
      math(EXPR pad "4 - ${digits}")
      string(REPEAT 0 ${pad} zeros)
      set(delay_hex "${zeros}${delay_hex}")
      file(STRINGS "${CSV}" latch_rows REGEX "^${NAME},06:")
      if(NOT latch_rows)
        message(FATAL_ERROR "latch: ${CSV} has no ${NAME} 06 row")
      endif()
      list(GET latch_rows 0 latch_row)
      string(REPLACE "," ";" latch_fields "${latch_row}")
      list(GET latch_fields 3 latch_expected)
      list(GET latch_fields 4 latch_source)
      string(REGEX REPLACE "!$" "" latch_expected "${latch_expected}")
      if(NOT latch_expected STREQUAL delay_hex)
        message(FATAL_ERROR "latch: ${NAME} 06 row expects ${latch_expected}, the observation derives ${delay_hex}")
      endif()
      if(NOT latch_source STREQUAL "derived")
        message(FATAL_ERROR "latch: ${NAME} 06 row source is '${latch_source}', not derived")
      endif()
      message(STATUS "latch: ${NAME} frames 59=${f59} 60=${f60} 61=${f61} 62=${f62}, 06 derives ${delay_hex}")
    elseif(EXPECT STREQUAL "early")
      if(NOT f59 STREQUAL BASE)
        message(FATAL_ERROR "latch: ${NAME} frame 59 is ${f59}, not the baseline ${BASE}")
      endif()
      if(NOT f60 STREQUAL SCROLLED)
        message(FATAL_ERROR "latch: ${NAME} frame 60 is ${f60}, not the pinned scrolled ${SCROLLED}")
      endif()
      if(NOT f61 STREQUAL BASE)
        message(FATAL_ERROR "latch: ${NAME} frame 61 is ${f61}, not the baseline ${BASE}")
      endif()
      if(BASE STREQUAL SCROLLED)
        message(FATAL_ERROR "latch: ${NAME} baseline and scrolled pins are the same digest ${BASE}")
      endif()
      message(STATUS "latch: ${NAME} control frames 59=${f59} 60=${f60} 61=${f61}: the scroll reached the write frame")
    else()
      message(FATAL_ERROR "latch: unknown EXPECT '${EXPECT}'")
    endif()
  elseif(CASE STREQUAL "count_control")
    # Run the judged image once, duplicate or drop one record line, then judge the copy with
    # WANT_RECORDS=16; the count check must fail with "record lines".
    execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --machine sms --video-mode sms
        --region ntsc-u --frames 40 --input ${INPUT} --mailbox
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "count control: exit ${rc}\n${err}")
    endif()
    string(REPLACE "\n" ";" lines "${out}")
    set(body "")
    set(mutated 0)
    foreach(line IN LISTS lines)
      if(line STREQUAL "")
        continue()
      endif()
      if(NOT mutated AND line MATCHES "^[0-9A-F][0-9A-F]=[0-9A-F]+ flags=")
        set(mutated 1)
        if(MODE STREQUAL "low")
          continue()
        endif()
        string(APPEND body "${line}\n")
        string(APPEND body "${line}\n")
        continue()
      endif()
      string(APPEND body "${line}\n")
    endforeach()
    file(WRITE "${OUT}" "${body}")
    set(ROM vdp_timing_sms2)
    set(PROFILE ntsc)
    set(WANT_RECORDS 16)
    include("${JUDGE}")
  elseif(CASE STREQUAL "nocart_hash")
    # The BIOS-only frame 60 hash is a literal pin, checked by the shared comparator, and it
    # differs from the test-card pin and from the fast-boot no-content picture: the positive half
    # of the two controls. The pin is a measured literal, never derived from the image here.
    foreach(var BIOS EXPECTED_HASH TESTCARD CHECK)
      if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "nocart_hash: -D${var} is required")
      endif()
    endforeach()
    # MACHINE, when set, names the profile the BIOS boots as; the Master System 2 default keeps
    # the existing rows unchanged and lets a Game Gear image use the same pin and controls.
    if(NOT MACHINE)
      set(MACHINE sms)
    endif()
    execute_process(COMMAND ${EMULATOR} ${RUN} --boot bios --bios ${BIOS} --machine ${MACHINE}
        --frames 60 --hash
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "frame 60 sha256 ([0-9a-f]+)")
      message(FATAL_ERROR "nocart_hash: --boot bios --hash: exit ${rc}\n${out}${err}")
    endif()
    set(bios_hash ${CMAKE_MATCH_1})
    set(pin_cmd ${EMULATOR} ${RUN} --boot bios --bios ${BIOS} --machine ${MACHINE} --frames 60 --hash)
    string(REPLACE ";" "\\;" pin_cmd "${pin_cmd}")
    execute_process(COMMAND ${CMAKE_COMMAND} -DCMD=${pin_cmd} -DEXPECTED=${EXPECTED_HASH} -P ${CHECK}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "nocart_hash: the BIOS-only frame 60 hash is not the pin\n${out}${err}")
    endif()
    execute_process(COMMAND ${EMULATOR} ${RUN} --boot fast --frames 60 --hash
      RESULT_VARIABLE rc OUTPUT_VARIABLE fast_out ERROR_VARIABLE fast_err)
    if(NOT rc STREQUAL "0" OR NOT fast_out MATCHES "frame 60 sha256 ([0-9a-f]+)")
      message(FATAL_ERROR "nocart_hash: --boot fast --hash: exit ${rc}\n${fast_out}${fast_err}")
    endif()
    set(fast_hash ${CMAKE_MATCH_1})
    if(bios_hash STREQUAL TESTCARD)
      message(FATAL_ERROR "nocart_hash: the BIOS-only picture equals the test-card pin ${TESTCARD}")
    endif()
    if(bios_hash STREQUAL fast_hash)
      message(FATAL_ERROR "nocart_hash: the BIOS-only picture equals the fast-boot no-content picture ${fast_hash}")
    endif()
    # DISTINCT, when set, is the 8 KiB control's frame pin: a paged image whose picture became the
    # control's would pass the other comparisons, so this one must fail.
    if(DEFINED DISTINCT AND NOT "${DISTINCT}" STREQUAL "" AND bios_hash STREQUAL DISTINCT)
      message(FATAL_ERROR "nocart_hash: the BIOS-only picture equals the 8 KiB control ${DISTINCT}")
    endif()
    message(STATUS "nocart_hash: ${bios_hash} differs from the test card and the fast boot")
  elseif(CASE STREQUAL "audio_pin")
    # The synthetic BIOS's sound is pinned as a whole audio-transitions line. Two runs must agree,
    # the transition count must be above zero (a silent image fails), and the digest must be 64 hex
    # digits. PIN is a measured literal in the registration, never derived from the image here.
    foreach(var BIOS PIN)
      if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "audio_pin: -D${var} is required")
      endif()
    endforeach()
    if(NOT MACHINE)
      set(MACHINE sms)
    endif()
    if(NOT FRAMES)
      set(FRAMES 60)
    endif()
    function(nocart_audio out err)
      execute_process(COMMAND ${EMULATOR} ${RUN} --boot bios --bios ${BIOS} --machine ${MACHINE}
          --frames ${FRAMES} --hash-audio
        RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE e)
      if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "audio_pin: --hash-audio ${BIOS}: exit ${rc}\n${text}${e}")
      endif()
      set(${out} "${text}" PARENT_SCOPE)
      set(${err} "${e}" PARENT_SCOPE)
    endfunction()
    nocart_audio(first first_err)
    nocart_audio(second second_err)
    if(NOT first STREQUAL second)
      message(FATAL_ERROR "audio_pin: two --hash-audio runs differ\n${first}${second}")
    endif()
    if(NOT first MATCHES "(^|\n)audio-transitions ${FRAMES} count ([0-9]+) sha256 ([0-9a-f]+)\n")
      message(FATAL_ERROR "audio_pin: no audio-transitions line\n${first}${first_err}")
    endif()
    set(count ${CMAKE_MATCH_2})
    set(digest ${CMAKE_MATCH_3})
    string(LENGTH "${digest}" digits)
    if(NOT digits EQUAL 64)
      message(FATAL_ERROR "audio_pin: the transitions digest is ${digits} hex digits, not 64")
    endif()
    if(NOT count GREATER 0)
      message(FATAL_ERROR "audio_pin: the image is silent (count 0)")
    endif()
    set(line "audio-transitions ${FRAMES} count ${count} sha256 ${digest}")
    if(NOT line STREQUAL PIN)
      message(FATAL_ERROR "audio_pin: '${line}' is not the pinned '${PIN}'")
    endif()
    if(NOT first MATCHES "(^|\n)audio-pcm ${FRAMES} ")
      message(FATAL_ERROR "audio_pin: no audio-pcm line\n${first}")
    endif()
    message(STATUS "audio_pin: ${line}")
  elseif(CASE STREQUAL "nocart_control")
    # MODE absent: the fast-boot no-content picture must differ from the BIOS-only picture;
    # FORCE=absent substitutes the BIOS-only hash for the fast-boot one, so the comparison is
    # equal and the script must fail with its named message. MODE testcard: the BIOS-only picture
    # must differ from the test-card pin; FORCE=testcard substitutes the pin, so it equals.
    foreach(var BIOS MODE)
      if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "nocart_control: -D${var} is required")
      endif()
    endforeach()
    function(nocart_hash60 out err)
      execute_process(COMMAND ${EMULATOR} ${RUN} ${ARGN} --frames 60 --hash
        RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE e)
      if(NOT rc STREQUAL "0" OR NOT text MATCHES "frame 60 sha256 ([0-9a-f]+)")
        message(FATAL_ERROR "nocart_control: cogmaster-run ${ARGN}: exit ${rc}\n${text}${e}")
      endif()
      set(${out} ${CMAKE_MATCH_1} PARENT_SCOPE)
      set(${err} "${e}" PARENT_SCOPE)
    endfunction()
    if(MODE STREQUAL "absent")
      nocart_hash60(fast fast_err --boot fast)
      nocart_hash60(bios bios_err --boot bios --bios ${BIOS} --machine sms)
      if(FORCE STREQUAL "absent")
        set(fast ${bios})
      endif()
      if(fast STREQUAL bios)
        message(FATAL_ERROR "the fast-boot no-content picture equals the BIOS-only picture")
      endif()
      message(STATUS "nocart_control: the fast-boot picture ${fast} differs from the BIOS-only ${bios}")
    elseif(MODE STREQUAL "testcard")
      if(NOT DEFINED TESTCARD OR "${TESTCARD}" STREQUAL "")
        message(FATAL_ERROR "nocart_control: -DTESTCARD is required for MODE testcard")
      endif()
      nocart_hash60(bios bios_err --boot bios --bios ${BIOS} --machine sms)
      if(FORCE STREQUAL "testcard")
        set(bios ${TESTCARD})
      endif()
      if(bios STREQUAL TESTCARD)
        message(FATAL_ERROR "the picture equals the test-card pin")
      endif()
      message(STATUS "nocart_control: the BIOS-only picture ${bios} differs from the test-card pin")
    else()
      message(FATAL_ERROR "nocart_control: unknown MODE '${MODE}'")
    endif()
  elseif(CASE STREQUAL "bios_gg_hash")
    # The Game Gear license screen and the cartridge's first frame are pinned literals, each checked
    # by the shared comparator; the two must differ, and the cartridge's first frame through the BIOS
    # must differ from its fast-boot frame. The no-cartridge BIOS-only picture must be static at
    # frames 2 and 60 and differ from the test-card pin. FORCE=equal substitutes the license hash for
    # the cartridge hash, so the comparison is equal and the script must fail with its named message.
    foreach(var CART BIOS LICENSE_FRAMES CART_FRAMES EXPECTED_HASH CART_HASH TESTCARD CHECK)
      if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "bios_gg_hash: -D${var} is required")
      endif()
    endforeach()
    function(gg_bios_hash out frames)
      execute_process(COMMAND ${EMULATOR} ${RUN} ${CART} --machine gg --boot bios --bios ${BIOS}
          --frames ${frames} --hash
        RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE e)
      if(NOT rc STREQUAL "0" OR NOT text MATCHES "frame ${frames} sha256 ([0-9a-f]+)")
        message(FATAL_ERROR "bios_gg_hash: --boot bios --frames ${frames}: exit ${rc}\n${text}${e}")
      endif()
      set(${out} ${CMAKE_MATCH_1} PARENT_SCOPE)
    endfunction()
    function(gg_pin_check frames expected label)
      set(cmd ${EMULATOR} ${RUN} ${CART} --machine gg --boot bios --bios ${BIOS}
          --frames ${frames} --hash)
      string(REPLACE ";" "\\;" cmd "${cmd}")
      execute_process(COMMAND ${CMAKE_COMMAND} -DCMD=${cmd} -DEXPECTED=${expected} -P ${CHECK}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "bios_gg_hash: the ${label} frame ${frames} hash is not the pin\n${out}${err}")
      endif()
    endfunction()
    gg_bios_hash(license ${LICENSE_FRAMES})
    gg_bios_hash(cart ${CART_FRAMES})
    if(FORCE STREQUAL "equal")
      set(cart ${license})
    endif()
    if(license STREQUAL cart)
      message(FATAL_ERROR "the license screen and the cartridge's first frame are the same picture")
    endif()
    gg_pin_check(${LICENSE_FRAMES} ${EXPECTED_HASH} license)
    gg_pin_check(${CART_FRAMES} ${CART_HASH} cartridge)
    # The same cartridge on the fast boot must not show the frame its BIOS boot shows, or a leg that
    # fell back to the fast boot would pass as a BIOS hand-off.
    execute_process(COMMAND ${EMULATOR} ${RUN} ${CART} --machine gg --frames ${CART_FRAMES} --hash
      RESULT_VARIABLE rc OUTPUT_VARIABLE fast_out ERROR_VARIABLE fast_err)
    if(NOT rc STREQUAL "0" OR NOT fast_out MATCHES "frame ${CART_FRAMES} sha256 ([0-9a-f]+)")
      message(FATAL_ERROR "bios_gg_hash: --boot fast --frames ${CART_FRAMES}: exit ${rc}\n${fast_out}${fast_err}")
    endif()
    set(fast ${CMAKE_MATCH_1})
    if(cart STREQUAL fast)
      message(FATAL_ERROR "the cartridge's first frame through the BIOS equals its fast-boot frame ${fast}")
    endif()
    function(gg_nocart_hash out frames)
      execute_process(COMMAND ${EMULATOR} ${RUN} --machine gg --boot bios --bios ${BIOS}
          --frames ${frames} --hash
        RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE e)
      if(NOT rc STREQUAL "0" OR NOT text MATCHES "frame ${frames} sha256 ([0-9a-f]+)")
        message(FATAL_ERROR "bios_gg_hash: no-cartridge --frames ${frames}: exit ${rc}\n${text}${e}")
      endif()
      set(${out} ${CMAKE_MATCH_1} PARENT_SCOPE)
    endfunction()
    gg_nocart_hash(nocart_two 2)
    gg_nocart_hash(nocart_sixty 60)
    if(NOT nocart_two STREQUAL nocart_sixty)
      message(FATAL_ERROR "the no-cartridge picture is not static: frame 2 ${nocart_two} differs from frame 60 ${nocart_sixty}")
    endif()
    if(nocart_two STREQUAL TESTCARD)
      message(FATAL_ERROR "the no-cartridge picture equals the test-card pin ${TESTCARD}")
    endif()
    message(STATUS "bios_gg_hash: license ${license} cartridge ${cart} static ${nocart_two}")
  elseif(CASE STREQUAL "pin")
    # The digest check above is the whole case: the image is not a cartridge, so nothing runs it.
  else()
    message(FATAL_ERROR "unknown CASE '${CASE}'")
  endif()
  return()
endif()

set(COGMASTER_FIXTURES_DIR ${PROJECT_BINARY_DIR}/fixtures)
set(fixtures_src ${PROJECT_SOURCE_DIR}/tests/roms/src)
set(fixtures_images "")
foreach(name IN ITEMS hello mapper_sega mapper_codemasters ports ports_gg boot_to_play boot_to_play_gg battery eeprom
    psg_sweep psg_sweep_gg fm_sweep sports_pad paddle glasses light_phaser cheat_compare cheat_ram cheat_xt
    megacart_4m multicart_2m janggun seojin korean_188 cardcatcher basic3 music_editor terebi)
  set(extension sms)
  set(image_name ${name})
  # The 4 MiB Megacart, the 2 MiB MkII Multicart, the 512 KiB Janggun and Seo Jin images, the
  # 64 KiB Card Catcher image, the 32 KiB BASIC Level 3 and Music Editor images and the 8 KiB
  # Terebi Oekaki image are cartridge bodies with no ROM header, so they are named .bin:
  # tests/cmake/hashes.cmake globs only .sms/.gg/.sg and skips them, while
  # scripts/fixture-registers.sh globs .bin and requires them in both registers. All are built only
  # and never committed.
  if(name STREQUAL "megacart_4m" OR name STREQUAL "multicart_2m" OR name STREQUAL "janggun" OR
     name STREQUAL "seojin" OR name STREQUAL "korean_188" OR name STREQUAL "cardcatcher" OR
     name STREQUAL "basic3" OR name STREQUAL "music_editor" OR name STREQUAL "terebi")
    set(extension bin)
  elseif(name STREQUAL "boot_to_play_gg")
    set(extension gg)
    set(image_name boot_to_play)
  elseif(name STREQUAL "psg_sweep_gg")
    set(extension gg)
    set(image_name psg_sweep)
  elseif(name STREQUAL "eeprom")
    set(extension gg)
  endif()
  set(image ${COGMASTER_FIXTURES_DIR}/${image_name}.${extension})
  set(identity_check "")
  set(owned_fixture_check ${CMAKE_COMMAND} -DHASH_ONLY=1 -DIMAGE=${image}
    -DFACT=${PROJECT_SOURCE_DIR}/tests/cart/fixture_facts.txt)
  if(name STREQUAL "battery")
    set(identity_check COMMAND ${owned_fixture_check} -DROW=1
      -P ${PROJECT_SOURCE_DIR}/tests/cart/fixture.cmake)
  elseif(name STREQUAL "eeprom")
    set(identity_check COMMAND ${owned_fixture_check} -DROW=2
      -P ${PROJECT_SOURCE_DIR}/tests/cart/fixture.cmake)
  elseif(name STREQUAL "sports_pad")
    set(identity_check COMMAND ${owned_fixture_check} -DROW=3
      -P ${PROJECT_SOURCE_DIR}/tests/cart/fixture.cmake)
  elseif(name STREQUAL "paddle")
    set(identity_check COMMAND ${owned_fixture_check} -DROW=4
      -P ${PROJECT_SOURCE_DIR}/tests/cart/fixture.cmake)
  elseif(name STREQUAL "cardcatcher")
    set(identity_check COMMAND ${owned_fixture_check} -DROW=9
      -P ${PROJECT_SOURCE_DIR}/tests/cart/fixture.cmake)
  endif()
  # The source directory is the assembler's working directory, so .INCLUDE
  # finds header.inc; the linker's is the build directory, so the link file
  # names the object without a path.
  add_custom_command(OUTPUT ${image}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${COGMASTER_FIXTURES_DIR}
    COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/${name}.o ${name}.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r ${fixtures_src}/${name}.link ${image}
    ${identity_check}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/${name}.asm ${fixtures_src}/${name}.link ${fixtures_src}/header.inc
      ${fixtures_src}/mailbox.inc ${fixtures_src}/ports.asm ${fixtures_src}/boot_to_play.asm
      ${fixtures_src}/psg_sweep.asm ${fixtures_src}/fm_sweep.asm
      ${PROJECT_SOURCE_DIR}/tests/cart/fixture_facts.txt ${PROJECT_SOURCE_DIR}/tests/cart/fixture.cmake
    COMMENT "Assembling the ${name} fixture"
    VERBATIM)
  list(APPEND fixtures_images ${image})
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/vdp_lines.link)
file(READ ${fixtures_src}/vdp_lines.link lines_link)
foreach(height IN ITEMS 192 224 240)
  string(REPLACE "vdp_lines.o" "vdp_lines_${height}.o" link "${lines_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/vdp_lines_${height}.sms)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/vdp_lines_${height}.link
    CONTENT "${link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D LINES_HEIGHT=${height}
      -o ${COGMASTER_FIXTURES_DIR}/vdp_lines_${height}.o vdp_lines.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r vdp_lines_${height}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/vdp_lines.asm ${fixtures_src}/vdp_lines.link
      ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
endforeach()
# One source builds fm_sweep and its Japan header variant: FIXTURE_REGION_CODE=3 is Master System Japan, so
# the library judge meets a cartridge whose header names Japan. The link file names the variant's object.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/fm_sweep.link)
file(READ ${fixtures_src}/fm_sweep.link fm_link)
string(REPLACE "fm_sweep.o" "fm_sweep_jp.o" link "${fm_link}")
set(image ${COGMASTER_FIXTURES_DIR}/fm_sweep_jp.sms)
file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/fm_sweep_jp.link CONTENT "${link}")
add_custom_command(OUTPUT ${image}
  COMMAND ${COGMASTER_WLA_Z80} -q -D FIXTURE_REGION_CODE=3
    -o ${COGMASTER_FIXTURES_DIR}/fm_sweep_jp.o fm_sweep.asm
  COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
    ${COGMASTER_WLALINK} -r fm_sweep_jp.link ${image}
  WORKING_DIRECTORY ${fixtures_src}
  DEPENDS ${fixtures_src}/fm_sweep.asm ${fixtures_src}/fm_sweep.link
    ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
list(APPEND fixtures_images ${image})
# One source builds the V counter table images, as vdp_lines does: LINES_HEIGHT picks the
# screen height and each image gets its own link file.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/vdp_vtable.link)
file(READ ${fixtures_src}/vdp_vtable.link vtable_link)
foreach(height IN ITEMS 192 224 240)
  string(REPLACE "vdp_vtable.o" "vdp_vtable_${height}.o" link "${vtable_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/vdp_vtable_${height}.sms)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/vdp_vtable_${height}.link
    CONTENT "${link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D LINES_HEIGHT=${height}
      -o ${COGMASTER_FIXTURES_DIR}/vdp_vtable_${height}.o vdp_vtable.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r vdp_vtable_${height}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/vdp_vtable.asm ${fixtures_src}/vdp_vtable.link
      ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
endforeach()
# One source builds the Pause NMI images, as vdp_vtable does.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/pause_nmi.link)
file(READ ${fixtures_src}/pause_nmi.link pause_link)
foreach(height IN ITEMS 192 224 240)
  string(REPLACE "pause_nmi.o" "pause_nmi_${height}.o" link "${pause_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/pause_nmi_${height}.sms)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/pause_nmi_${height}.link
    CONTENT "${link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D LINES_HEIGHT=${height}
      -o ${COGMASTER_FIXTURES_DIR}/pause_nmi_${height}.o pause_nmi.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r pause_nmi_${height}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/pause_nmi.asm ${fixtures_src}/pause_nmi.link
      ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
endforeach()
# One source builds the VDP timing diagnostic images, one per profile: VDP_TIMING_PROFILE picks
# the header and the profile-dependent records, and each image gets its own committed link file.
# Profile 1 is the Master System 1, 2 the Master System 2, 3 the Japanese SMS / Mark III (the
# source sets region code 3) and 4 the Game Gear (the source sets FIXTURE_GG and the image is .gg).
foreach(spec IN ITEMS sms1:1:sms sms2:2:sms jp:3:sms gg:4:gg)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 vdp_timing_name)
  list(GET spec 1 vdp_timing_profile)
  list(GET spec 2 vdp_timing_extension)
  set(vdp_timing_image ${COGMASTER_FIXTURES_DIR}/vdp_timing_${vdp_timing_name}.${vdp_timing_extension})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${fixtures_src}/vdp_timing_${vdp_timing_name}.link)
  add_custom_command(OUTPUT ${vdp_timing_image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D VDP_TIMING_PROFILE=${vdp_timing_profile}
      -o ${COGMASTER_FIXTURES_DIR}/vdp_timing_${vdp_timing_name}.o vdp_timing.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r ${fixtures_src}/vdp_timing_${vdp_timing_name}.link ${vdp_timing_image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/vdp_timing.asm ${fixtures_src}/vdp_timing_${vdp_timing_name}.link
      ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${vdp_timing_image})
endforeach()
# One control build of the same source: VDP_TIMING_LATCH_CONTROL moves the record-06 R9 write into
# the vblank before the field latch, at the frame-59 interrupt, so the same scroll reaches the
# write frame and the frame-60 pin cannot be frozen. It gets a generated link file; the committed
# profile link files are unchanged.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${fixtures_src}/vdp_timing_sms2.link)
file(READ ${fixtures_src}/vdp_timing_sms2.link latch_control_link)
string(REPLACE "vdp_timing_sms2.o" "vdp_timing_latch_control.o"
  latch_control_link "${latch_control_link}")
file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/vdp_timing_latch_control.link
  CONTENT "${latch_control_link}")
set(vdp_timing_latch_control_image
  ${COGMASTER_FIXTURES_DIR}/vdp_timing_latch_control.sms)
add_custom_command(OUTPUT ${vdp_timing_latch_control_image}
  COMMAND ${COGMASTER_WLA_Z80} -q -D VDP_TIMING_PROFILE=2 -D VDP_TIMING_LATCH_CONTROL=1
    -o ${COGMASTER_FIXTURES_DIR}/vdp_timing_latch_control.o vdp_timing.asm
  COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
    ${COGMASTER_WLALINK} -r vdp_timing_latch_control.link ${vdp_timing_latch_control_image}
  WORKING_DIRECTORY ${fixtures_src}
  DEPENDS ${fixtures_src}/vdp_timing.asm ${fixtures_src}/vdp_timing_sms2.link
    ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
list(APPEND fixtures_images ${vdp_timing_latch_control_image})
# One hostile variant per profile that reaches the legacy span: the same source with
# VDP_TIMING_HOSTILE=1 fills VRAM with deterministic garbage and cycles the legacy mode nibble
# every frame, so the guest spins in the legacy span. The native Game Gear is excluded: its legacy
# modes fault, so it does not reach the span. Each hostile image gets its own generated link file;
# the four committed profile link files are unchanged.
foreach(spec IN ITEMS sms1:1:sms:vdp_timing_sms1 sms2:2:sms:vdp_timing_sms2
    jp:3:sms:vdp_timing_jp gg_sms:4:gg:vdp_timing_gg)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 hostile_name)
  list(GET spec 1 hostile_profile)
  list(GET spec 2 hostile_extension)
  list(GET spec 3 hostile_source)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${fixtures_src}/${hostile_source}.link)
  file(READ ${fixtures_src}/${hostile_source}.link hostile_link)
  string(REPLACE "${hostile_source}.o" "vdp_timing_hostile_${hostile_name}.o"
    hostile_link "${hostile_link}")
  set(hostile_image
    ${COGMASTER_FIXTURES_DIR}/vdp_timing_hostile_${hostile_name}.${hostile_extension})
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/vdp_timing_hostile_${hostile_name}.link
    CONTENT "${hostile_link}")
  add_custom_command(OUTPUT ${hostile_image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D VDP_TIMING_PROFILE=${hostile_profile}
      -D VDP_TIMING_HOSTILE=1
      -o ${COGMASTER_FIXTURES_DIR}/vdp_timing_hostile_${hostile_name}.o vdp_timing.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r vdp_timing_hostile_${hostile_name}.link ${hostile_image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/vdp_timing.asm ${fixtures_src}/${hostile_source}.link
      ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${hostile_image})
endforeach()
# One source builds the wait-for-interrupt image: it sets no IM and writes no VDP register, so only the
# hand-off's R1 $A0 and IM 1 make its EI/HALT wake and reach the $0038 vector.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/handoff_irq.link)
set(handoff_irq_image ${COGMASTER_FIXTURES_DIR}/handoff_irq.sms)
add_custom_command(OUTPUT ${handoff_irq_image}
  COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/handoff_irq.o handoff_irq.asm
  COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
    ${COGMASTER_WLALINK} -r ${fixtures_src}/handoff_irq.link ${handoff_irq_image}
  WORKING_DIRECTORY ${fixtures_src}
  DEPENDS ${fixtures_src}/handoff_irq.asm ${fixtures_src}/handoff_irq.link
    ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
list(APPEND fixtures_images ${handoff_irq_image})
# One source builds the Spider-Man timing image: like handoff_irq it waits on EI/HALT and writes no VDP
# register, so the blank-but-live shape the library measured is reproduced by the hand-off and this program.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/spiderman_shape.link)
set(spiderman_shape_image ${COGMASTER_FIXTURES_DIR}/spiderman_shape.sms)
add_custom_command(OUTPUT ${spiderman_shape_image}
  COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/spiderman_shape.o spiderman_shape.asm
  COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
    ${COGMASTER_WLALINK} -r ${fixtures_src}/spiderman_shape.link ${spiderman_shape_image}
  WORKING_DIRECTORY ${fixtures_src}
  DEPENDS ${fixtures_src}/spiderman_shape.asm ${fixtures_src}/spiderman_shape.link
    ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
list(APPEND fixtures_images ${spiderman_shape_image})
# One source builds the Korean, Zemina and 4 PAK images, as vdp_lines does: FIXTURE_BOARD picks
# the board and each image gets its own link file.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/mapper_korean.link)
file(READ ${fixtures_src}/mapper_korean.link korean_link)
foreach(spec IN ITEMS korean:1 zemina:2 hes_4pak:3)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 board)
  list(GET spec 1 board_number)
  string(REPLACE "mapper_korean.o" "mapper_${board}.o" link "${korean_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/mapper_${board}.sms)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/mapper_${board}.link CONTENT "${link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D FIXTURE_BOARD=${board_number}
      -o ${COGMASTER_FIXTURES_DIR}/mapper_${board}.o mapper_korean.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r mapper_${board}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/mapper_korean.asm ${fixtures_src}/mapper_korean.link
      ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
endforeach()
# One source builds the BIOS-shaped test image, its probe cartridge and the four bad images:
# name:extension:selector, as vdp_lines does. The image is not a cartridge and has no header.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/bios_shape.link)
file(READ ${fixtures_src}/bios_shape.link bios_link)
set(bios_images bios_probe bios_shape bios_shape_bad_ram bios_shape_bad_sp
    bios_shape_bad_im
    bios_shape_bad_reg)
foreach(spec IN ITEMS bios_probe:sms:PROBE=1 bios_shape:bin:FULL=1 bios_shape_bad_ram:bin:BAD_RAM=1
    bios_shape_bad_sp:bin:BAD_SP=1
    bios_shape_bad_im:bin:BAD_IM=1
    bios_shape_bad_reg:bin:BAD_REG=1)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 name)
  list(GET spec 1 extension)
  list(GET spec 2 define)
  string(REPLACE "bios_shape.o" "${name}.o" link "${bios_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/${name}.${extension})
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/${name}.link CONTENT "${link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D ${define} -o ${COGMASTER_FIXTURES_DIR}/${name}.o bios_shape.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r ${name}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/bios_shape.asm ${fixtures_src}/bios_shape.link VERBATIM)
  list(APPEND fixtures_images ${image})
endforeach()
# The synthetic no-cartridge BIOS: one MIT source, one 8 KiB bank, built only and never committed.
# Its digest is pinned in tests/built/expected.txt and judged by fixtures.bios_nocart.pin.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/bios_nocart.link)
set(bios_nocart_image ${COGMASTER_FIXTURES_DIR}/bios_nocart.bin)
add_custom_command(OUTPUT ${bios_nocart_image}
  COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/bios_nocart.o bios_nocart.asm
  COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
    ${COGMASTER_WLALINK} -r ${fixtures_src}/bios_nocart.link ${bios_nocart_image}
  WORKING_DIRECTORY ${fixtures_src}
  DEPENDS ${fixtures_src}/bios_nocart.asm ${fixtures_src}/bios_nocart.link
    ${fixtures_src}/mailbox.inc VERBATIM)
list(APPEND fixtures_images ${bios_nocart_image})
# The synthetic Game Gear pair: one MIT 1 KiB BIOS that branches on the cartridge header, and one
# MIT 32 KiB Game Gear cartridge. Both are built only and never committed; their digests are
# pinned in tests/built/expected.txt and judged by fixtures.bios_gg.pin and .cart_pin.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/bios_gg.link
  ${fixtures_src}/bios_gg_cart.link)
set(bios_gg_image ${COGMASTER_FIXTURES_DIR}/bios_gg.bin)
add_custom_command(OUTPUT ${bios_gg_image}
  COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/bios_gg.o bios_gg.asm
  COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
    ${COGMASTER_WLALINK} -r ${fixtures_src}/bios_gg.link ${bios_gg_image}
  WORKING_DIRECTORY ${fixtures_src}
  DEPENDS ${fixtures_src}/bios_gg.asm ${fixtures_src}/bios_gg.link
    ${fixtures_src}/mailbox.inc VERBATIM)
list(APPEND fixtures_images ${bios_gg_image})
set(bios_gg_cart_image ${COGMASTER_FIXTURES_DIR}/bios_gg_cart.gg)
add_custom_command(OUTPUT ${bios_gg_cart_image}
  COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/bios_gg_cart.o bios_gg_cart.asm
  COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
    ${COGMASTER_WLALINK} -r ${fixtures_src}/bios_gg_cart.link ${bios_gg_cart_image}
  WORKING_DIRECTORY ${fixtures_src}
  DEPENDS ${fixtures_src}/bios_gg_cart.asm ${fixtures_src}/bios_gg_cart.link
    ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
list(APPEND fixtures_images ${bios_gg_cart_image})
# One MIT source builds the synthetic paged BIOS at 8 and 16 banks (128 and 256 KiB): PAGES picks the
# bank count, so every built image is exactly PAGES x 16 KiB. Built only, never committed or packaged.
foreach(spec IN ITEMS 8:128 16:256)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 pages)
  list(GET spec 1 banks)
  set(bios_paged_image ${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.link
    CONTENT "[objects]\nbios_paged_${banks}.o\n")
  add_custom_command(OUTPUT ${bios_paged_image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D PAGES=${pages}
      -o ${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.o bios_paged.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r bios_paged_${banks}.link ${bios_paged_image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/bios_paged.asm ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${bios_paged_image})
endforeach()
# One function builds every Graphics I and II image from two sources, as vdp_lines builds its three: the
# image name, the source (legacy_modes or legacy_sprites) and the -D define that picks the variant. Each
# image gets its own link file, because the linker names the object it reads.
function(fixtures_legacy_image name source define)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/${source}.link)
  file(READ ${fixtures_src}/${source}.link legacy_link)
  string(REPLACE "${source}.o" "${name}.o" legacy_link "${legacy_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/${name}.sms)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/${name}.link CONTENT "${legacy_link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D ${define} -o ${COGMASTER_FIXTURES_DIR}/${name}.o ${source}.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r ${name}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/${source}.asm ${fixtures_src}/${source}.link
      ${fixtures_src}/header.inc ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
  set(fixtures_images ${fixtures_images} PARENT_SCOPE)
endfunction()
fixtures_legacy_image(legacy_modes_g1 legacy_modes V_G1=1)
fixtures_legacy_image(legacy_modes_g2 legacy_modes V_G2=1)
fixtures_legacy_image(legacy_modes_g2_masked legacy_modes V_G2_MASKED=1)
fixtures_legacy_image(legacy_modes_g2_late legacy_modes V_G2_LATE=1)
fixtures_legacy_image(legacy_modes_g2_switch legacy_modes V_G2_SWITCH=1)
fixtures_legacy_image(legacy_sprites legacy_sprites V_SPRITES=1)
# The text and multicolour scenes built as Master System images (not headerless): the same
# legacy_modes source with the V_SG_TEXT and V_SG_MULTI scenes, which also run the colour-RAM
# loop, so the Game Gear in Master System video mode reads its own palette entries.
fixtures_legacy_image(legacy_modes_text legacy_modes V_SG_TEXT=1)
fixtures_legacy_image(legacy_modes_multi legacy_modes V_SG_MULTI=1)
# The headerless SG-1000 images build from sg_modes.asm, which defines HEADERLESS, its own bank map
# and one of V_SG_G1 or V_SG_G2, and includes legacy_modes.asm. The .sg extension is what tells the
# runner and the library the machine, so no TMR SEGA header is written.
function(fixtures_sg_image name define)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/sg_modes.link)
  file(READ ${fixtures_src}/sg_modes.link sg_link)
  string(REPLACE "sg_modes.o" "${name}.o" sg_link "${sg_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/${name}.sg)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/${name}.link CONTENT "${sg_link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D ${define} -o ${COGMASTER_FIXTURES_DIR}/${name}.o sg_modes.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r ${name}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/sg_modes.asm ${fixtures_src}/sg_modes.link
      ${fixtures_src}/legacy_modes.asm VERBATIM)
  list(APPEND fixtures_images ${image})
  set(fixtures_images ${fixtures_images} PARENT_SCOPE)
endfunction()
fixtures_sg_image(sg_modes_g1 V_SG_G1=1)
fixtures_sg_image(sg_modes_g2 V_SG_G2=1)
fixtures_sg_image(sg_modes_text V_SG_TEXT=1)
fixtures_sg_image(sg_modes_multi V_SG_MULTI=1)
# The headerless SG-1000 RAM-window board images build from sg_board.asm, one variant per -D
# define. Each is 32 KiB with no TMR SEGA header; the .sg extension tells the runner and the
# library the machine.
function(fixtures_sg_board_image name define)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/sg_board.link)
  file(READ ${fixtures_src}/sg_board.link sg_board_link)
  string(REPLACE "sg_board.o" "${name}.o" sg_board_link "${sg_board_link}")
  set(image ${COGMASTER_FIXTURES_DIR}/${name}.sg)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/${name}.link CONTENT "${sg_board_link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -D ${define} -o ${COGMASTER_FIXTURES_DIR}/${name}.o sg_board.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r ${name}.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/sg_board.asm ${fixtures_src}/sg_board.link VERBATIM)
  list(APPEND fixtures_images ${image})
  set(fixtures_images ${fixtures_images} PARENT_SCOPE)
endfunction()
fixtures_sg_board_image(sg_board_castle V_SG_BOARD_CASTLE=1)
fixtures_sg_board_image(sg_board_othello V_SG_BOARD_OTHELLO=1)
fixtures_sg_board_image(sg_board_dahjee_a V_SG_BOARD_DAHJEE_A=1)
fixtures_sg_board_image(sg_board_dahjee_b V_SG_BOARD_DAHJEE_B=1)
fixtures_sg_board_image(sg_board_scan V_SG_BOARD_SCAN=1)
fixtures_sg_board_image(sg_board_tie V_SG_BOARD_TIE=1)
# The headerless SC-3000 work-RAM mirror fixture: one 32 KiB image with no TMR SEGA header,
# assembled from sc3000_ram.asm with the shared mailbox. It builds as .sg so the two extension
# globs stay untouched; the mailbox runs name the machine, so the same bytes are the SC-3000
# proof and the SG-1000 control.
function(fixtures_sc3000_image)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/sc3000_ram.link)
  file(READ ${fixtures_src}/sc3000_ram.link sc3000_link)
  set(image ${COGMASTER_FIXTURES_DIR}/sc3000_ram.sg)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/sc3000_ram.link CONTENT "${sc3000_link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/sc3000_ram.o sc3000_ram.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r sc3000_ram.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/sc3000_ram.asm ${fixtures_src}/sc3000_ram.link
      ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
  set(fixtures_images ${fixtures_images} PARENT_SCOPE)
endfunction()
fixtures_sc3000_image()
# The headerless SC-3000 PPI fixture: one 32 KiB image with no TMR SEGA header, assembled from
# sc3000_ppi.asm with the shared mailbox. It builds as .sg so the two extension globs stay
# untouched; the mailbox runs name the machine, so the same bytes are the SC-3000 proof and the
# SG-1000 control.
function(fixtures_sc3000_ppi_image)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/sc3000_ppi.link)
  file(READ ${fixtures_src}/sc3000_ppi.link sc3000_ppi_link)
  set(image ${COGMASTER_FIXTURES_DIR}/sc3000_ppi.sg)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/sc3000_ppi.link CONTENT "${sc3000_ppi_link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/sc3000_ppi.o sc3000_ppi.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r sc3000_ppi.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/sc3000_ppi.asm ${fixtures_src}/sc3000_ppi.link
      ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
  set(fixtures_images ${fixtures_images} PARENT_SCOPE)
endfunction()
fixtures_sc3000_ppi_image()
# The headerless SC-3000 keyboard fixture: one 32 KiB image with no TMR SEGA header, assembled from
# sc3000_keyboard.asm with the shared mailbox. It builds as .sg so the two extension globs stay
# untouched; the mailbox runs name the machine, so the same bytes are the SC-3000 proof and the
# SG-1000 control.
function(fixtures_sc3000_keyboard_image)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${fixtures_src}/sc3000_keyboard.link)
  file(READ ${fixtures_src}/sc3000_keyboard.link sc3000_keyboard_link)
  set(image ${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.sg)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.link
    CONTENT "${sc3000_keyboard_link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.o
      sc3000_keyboard.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r sc3000_keyboard.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/sc3000_keyboard.asm ${fixtures_src}/sc3000_keyboard.link
      ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
  set(fixtures_images ${fixtures_images} PARENT_SCOPE)
endfunction()
fixtures_sc3000_keyboard_image()
# The headerless SG-1000 status fixture: one 32 KiB image with no TMR SEGA header, assembled from
# status_bits.asm with the shared mailbox. The .sg extension selects the machine.
function(fixtures_sg_status_image)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fixtures_src}/status_bits.link)
  file(READ ${fixtures_src}/status_bits.link status_link)
  set(image ${COGMASTER_FIXTURES_DIR}/status_bits.sg)
  file(GENERATE OUTPUT ${COGMASTER_FIXTURES_DIR}/status_bits.link CONTENT "${status_link}")
  add_custom_command(OUTPUT ${image}
    COMMAND ${COGMASTER_WLA_Z80} -q -o ${COGMASTER_FIXTURES_DIR}/status_bits.o status_bits.asm
    COMMAND ${CMAKE_COMMAND} -E chdir ${COGMASTER_FIXTURES_DIR}
      ${COGMASTER_WLALINK} -r status_bits.link ${image}
    WORKING_DIRECTORY ${fixtures_src}
    DEPENDS ${fixtures_src}/status_bits.asm ${fixtures_src}/status_bits.link
      ${fixtures_src}/mailbox.inc VERBATIM)
  list(APPEND fixtures_images ${image})
  set(fixtures_images ${fixtures_images} PARENT_SCOPE)
endfunction()
fixtures_sg_status_image()
add_custom_target(cogmaster-fixtures ALL DEPENDS ${fixtures_images})

# Fault prevented: a fixture the build assembles but tests/built/expected.txt, the # built: block in
# tests/roms/manifest.txt or the tests/diag/expected.csv names disagree about. The script compares both
# ways and names the register that lost or gained an entry. A local rerun over a stale build directory
# fails too, so clear it first: rm -rf build/<preset>/fixtures.
cogmaster_add_test(NAME fixtures.registers
  COMMAND ${COGMASTER_SH} ${PROJECT_SOURCE_DIR}/scripts/fixture-registers.sh
    ${COGMASTER_FIXTURES_DIR} ${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    ${PROJECT_SOURCE_DIR}/tests/roms/manifest.txt ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a register check that accepts a digest register missing a built image. The copy drops
# the hello row from tests/built/expected.txt and the script must exit 1 naming that register.
file(READ ${PROJECT_SOURCE_DIR}/tests/built/expected.txt fixtures_registers_expected)
string(REGEX REPLACE "\nhello [^\n]*" "" fixtures_registers_expected "${fixtures_registers_expected}")
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/expected-without-hello.txt
  CONTENT "${fixtures_registers_expected}" @ONLY NEWLINE_STYLE UNIX)
set(fixtures_registers_cmd ${COGMASTER_SH} ${PROJECT_SOURCE_DIR}/scripts/fixture-registers.sh
  ${COGMASTER_FIXTURES_DIR} ${PROJECT_BINARY_DIR}/tests/expected-without-hello.txt
  ${PROJECT_SOURCE_DIR}/tests/roms/manifest.txt ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv)
string(REPLACE ";" "$<SEMICOLON>" fixtures_registers_cmd "${fixtures_registers_cmd}")
cogmaster_add_test(NAME fixtures.registers.control.expected
  COMMAND ${CMAKE_COMMAND} "-DCMD=${fixtures_registers_cmd}" -DCODE=1
    "-DREGEX=fixture-registers: tests/built/expected\\.txt and the built fixtures differ"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a register check that accepts a manifest register missing a built image. The copy drops
# the # built: hello line from tests/roms/manifest.txt and the script must exit 1 naming that register.
file(READ ${PROJECT_SOURCE_DIR}/tests/roms/manifest.txt fixtures_registers_manifest)
string(REGEX REPLACE "\n# built: hello" "" fixtures_registers_manifest "${fixtures_registers_manifest}")
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/manifest-without-hello.txt
  CONTENT "${fixtures_registers_manifest}" @ONLY NEWLINE_STYLE UNIX)
set(fixtures_registers_cmd ${COGMASTER_SH} ${PROJECT_SOURCE_DIR}/scripts/fixture-registers.sh
  ${COGMASTER_FIXTURES_DIR} ${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  ${PROJECT_BINARY_DIR}/tests/manifest-without-hello.txt ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv)
string(REPLACE ";" "$<SEMICOLON>" fixtures_registers_cmd "${fixtures_registers_cmd}")
cogmaster_add_test(NAME fixtures.registers.control.manifest
  COMMAND ${CMAKE_COMMAND} "-DCMD=${fixtures_registers_cmd}" -DCODE=1
    "-DREGEX=fixture-registers: tests/roms/manifest\\.txt and the built fixtures differ"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

add_executable(cogmaster-test-lines ${CMAKE_CURRENT_LIST_DIR}/lines.c
  ${PROJECT_SOURCE_DIR}/runner/sha256.c)
target_include_directories(cogmaster-test-lines PRIVATE ${PROJECT_SOURCE_DIR}/runner)
target_link_libraries(cogmaster-test-lines PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-lines)

add_executable(cogmaster-test-play ${CMAKE_CURRENT_LIST_DIR}/play.c
  ${PROJECT_SOURCE_DIR}/runner/sha256.c)
target_include_directories(cogmaster-test-play PRIVATE ${PROJECT_SOURCE_DIR}/runner)
target_link_libraries(cogmaster-test-play PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-play)

# The closed-form oracle for the Graphics I and II images: it prints the expected digest and compares
# a run with it. A later test registers the comparisons; this one checks the oracle itself.
add_executable(cogmaster-test-legacy-fixture ${CMAKE_CURRENT_LIST_DIR}/legacy.c
  ${PROJECT_SOURCE_DIR}/runner/sha256.c)
target_include_directories(cogmaster-test-legacy-fixture PRIVATE ${PROJECT_SOURCE_DIR}/runner)
target_link_libraries(cogmaster-test-legacy-fixture PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-legacy-fixture)

# The closed-form keyboard oracle: the 62-cell matrix and the PPI/ghost model written independently
# of src/ppi.c (no internal.h, no src/ppi.c), so a wrong core cannot pass itself.
add_executable(cogmaster-test-keyboard-fixture ${CMAKE_CURRENT_LIST_DIR}/keyboard.c)
target_link_libraries(cogmaster-test-keyboard-fixture PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-keyboard-fixture)

# Fault prevented: an oracle that disagrees with the model, which would make every comparison
# against it a comparison with a wrong answer, and a sc3000_keyboard CSV row typed by hand instead
# of computed by the model. literals checks every row of both machines against the model.
# Timeout: 10 s floor; no run.
cogmaster_add_test(NAME fixtures.sc3000_keyboard.oracle
  COMMAND cogmaster-test-keyboard-fixture - - - literals
    ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: guest-only rendering regressions across both TV standards and every height.
foreach(tv IN ITEMS ntsc pal)
  foreach(height IN ITEMS 192 224 240)
    cogmaster_add_test(NAME fixtures.vdp_lines.pixels.${tv}.${height}
      COMMAND cogmaster-test-lines ${COGMASTER_FIXTURES_DIR}/vdp_lines_${height}.sms ${height} ${tv}
      LABELS fixtures portable TIMEOUT 10)
  endforeach()
endforeach()

# Fault prevented: an oracle that disagrees with hand-computed pixels or status bytes, which would make
# every later comparison against it a comparison with a wrong answer, and a legacy_sprites row of
# tests/diag/expected.csv that is typed by hand instead of computed by legacy_status.
# Timeout: 10 s floor; 2 x 0.12 s, slowest of 1 run (9 lanes), run 43562888383.
cogmaster_add_test(NAME fixtures.legacy.oracle
  COMMAND cogmaster-test-legacy-fixture - all all literals
    ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
  LABELS fixtures portable TIMEOUT 10)

string(REPLACE ";" "$<SEMICOLON>" fixtures_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")

# Fault prevented: blank content video or a runner digest shared with a bad renderer.
cogmaster_add_test(NAME fixtures.boot_to_play
  COMMAND ${CMAKE_COMMAND} -DCASE=play -DNAME=boot_to_play
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DORACLE=$<TARGET_FILE:cogmaster-test-play> -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

set(play_input ${PROJECT_BINARY_DIR}/tests/play.input)
set(play_body "")
foreach(frame RANGE 1 14)
  set(pad 00)
  if(frame EQUAL 5 OR frame EQUAL 6 OR frame EQUAL 8)
    set(pad 10)
  endif()
  string(APPEND play_body "p1=${pad} p2=00 pause=0 reset=0 start=0\n")
endforeach()
file(WRITE ${play_input} "${play_body}")
set(play_pad2 "")
foreach(frame RANGE 1 14)
  set(pad 00)
  if(frame EQUAL 5 OR frame EQUAL 6 OR frame EQUAL 8)
    set(pad 10)
  endif()
  string(APPEND play_pad2 "p1=00 p2=${pad} pause=0 reset=0 start=0\n")
endforeach()
file(WRITE ${PROJECT_BINARY_DIR}/tests/play-pad2.input "${play_pad2}")
set(play_both "")
foreach(frame RANGE 1 14)
  set(p1 00)
  set(p2 00)
  if(frame EQUAL 5 OR frame EQUAL 6 OR frame EQUAL 8)
    set(p1 10)
  endif()
  if(frame EQUAL 6 OR frame EQUAL 7 OR frame EQUAL 10)
    set(p2 10)
  endif()
  string(APPEND play_both "p1=${p1} p2=${p2} pause=0 reset=0 start=0\n")
endforeach()
file(WRITE ${PROJECT_BINARY_DIR}/tests/play-both.input "${play_both}")
# The Pause script: 40 records, the button held on frames 3 to 7 (one edge, so one NMI) and again on
# frame 20 (a second edge), as pause_nmi expects. Written with Unix line ends on every host.
set(pause_input ${PROJECT_BINARY_DIR}/tests/pause.input)
set(pause_body "")
foreach(frame RANGE 1 40)
  set(pause 0)
  if((frame GREATER 2 AND frame LESS 8) OR frame EQUAL 20)
    set(pause 1)
  endif()
  string(APPEND pause_body "p1=00 p2=00 pause=${pause} reset=0 start=0\n")
endforeach()
file(CONFIGURE OUTPUT ${pause_input} CONTENT "${pause_body}" NEWLINE_STYLE UNIX @ONLY)
cogmaster_add_test(NAME fixtures.boot_to_play.both_pads
  COMMAND ${CMAKE_COMMAND} -DCASE=play -DNAME=boot_to_play -DBOTH=1
    -DINPUT=${PROJECT_BINARY_DIR}/tests/play-both.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DORACLE=$<TARGET_FILE:cogmaster-test-play> -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
set(gg_body "")
foreach(frame RANGE 1 14)
  set(start 0)
  if(frame EQUAL 5 OR frame EQUAL 6 OR frame EQUAL 8)
    set(start 1)
  endif()
  string(APPEND gg_body "p1=00 p2=00 pause=0 reset=0 start=${start}\n")
endforeach()
file(WRITE ${PROJECT_BINARY_DIR}/tests/play-gg.input "${gg_body}")
foreach(variant IN ITEMS baseline start)
  set(input "")
  if(variant STREQUAL "start")
    set(input -DINPUT=${PROJECT_BINARY_DIR}/tests/play-gg.input)
  endif()
  cogmaster_add_test(NAME fixtures.boot_to_play.gg.${variant}
    COMMAND ${CMAKE_COMMAND} -DCASE=play -DNAME=boot_to_play_gg ${input}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.gg
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DORACLE=$<TARGET_FILE:cogmaster-test-play> -DRUN=$<TARGET_FILE:cogmaster-run>
      "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
cogmaster_add_test(NAME fixtures.boot_to_play.pad2
  COMMAND ${CMAKE_COMMAND} -DCASE=play -DNAME=boot_to_play -DPAD2=1
    -DINPUT=${PROJECT_BINARY_DIR}/tests/play-pad2.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DORACLE=$<TARGET_FILE:cogmaster-test-play> -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# Fault prevented: held input counting twice, late boundary input, or disconnected pins sticking.
cogmaster_add_test(NAME fixtures.boot_to_play.input
  COMMAND ${CMAKE_COMMAND} -DCASE=play -DNAME=boot_to_play -DINPUT=${play_input}
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DORACLE=$<TARGET_FILE:cogmaster-test-play> -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

string(REPLACE ";" "|" fixtures_inner_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
set(cmd ${CMAKE_COMMAND} -DCASE=play -DNAME=boot_to_play -DWRONG=1
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.sms
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DORACLE=$<TARGET_FILE:cogmaster-test-play> -DRUN=$<TARGET_FILE:cogmaster-run>
  "-DEMULATOR=${fixtures_inner_emulator}" -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
# Fault prevented: a digest comparator accepting one changed expected pixel.
cogmaster_add_test(NAME fixtures.boot_to_play.wrong_hash
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=native frame mismatch"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a legacy renderer that disagrees with the closed-form oracle on a dot of a Graphics I
# or II image, on any of the three profiles, or a runner hash that differs from the oracle digest. Each
# row is <variant>:<frames>:<profiles that also compare the runner hash>; the static images are complete
# from frame 17 (Graphics I from frame 3), the late image from frame 616 (16 load frames and 600 counted
# ones), and the switch image is judged at the frame its switch line is pinned for, by dot, not by hash.
# Text and multicolour are the Master System capability: their images are complete from frame 17 and
# every profile compares the runner hash.
# Timeout: 10 s floor for the static and switch images, 2 x 0.51 s; 29 s for the late image, 2 x 14.02 s
# (g2_late.sms2 on be32), slowest of 1 run (9 lanes), run 43562888383.
foreach(spec IN ITEMS g1:20:all g2:20:all g2_masked:20:all g2_late:620:sms2 g2_switch:30:none
    text:20:all multi:20:all)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 legacy_variant)
  list(GET spec 1 legacy_frames)
  list(GET spec 2 legacy_runner)
  set(legacy_timeout 10)
  if(legacy_variant STREQUAL "g2_late")
    set(legacy_timeout 29)
  endif()
  foreach(legacy_profile IN ITEMS sms1 sms2 gg_sms)
    set(legacy_flag "")
    if(legacy_runner STREQUAL "all" OR legacy_runner STREQUAL legacy_profile)
      set(legacy_flag -DRUNNER=1)
    endif()
    cogmaster_add_test(NAME fixtures.legacy_modes.${legacy_variant}.${legacy_profile}
      COMMAND ${CMAKE_COMMAND} -DCASE=legacy -DNAME=legacy_modes_${legacy_variant}
        -DVARIANT=${legacy_variant} -DPROFILE=${legacy_profile} -DFRAMES=${legacy_frames} ${legacy_flag}
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/legacy_modes_${legacy_variant}.sms
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DORACLE=$<TARGET_FILE:cogmaster-test-legacy-fixture> -DRUN=$<TARGET_FILE:cogmaster-run>
        "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
      LABELS fixtures portable TIMEOUT ${legacy_timeout})
  endforeach()
endforeach()
set(cmd ${CMAKE_COMMAND} -DCASE=legacy -DNAME=legacy_modes_g1 -DVARIANT=g1 -DPROFILE=sms2
  -DFRAMES=20 -DRUNNER=1 -DWRONG=1
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/legacy_modes_g1.sms
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DORACLE=$<TARGET_FILE:cogmaster-test-legacy-fixture> -DRUN=$<TARGET_FILE:cogmaster-run>
  "-DEMULATOR=${fixtures_inner_emulator}" -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
# Fault prevented: a legacy digest comparator accepting a digest that no frame has.
cogmaster_add_test(NAME fixtures.legacy_modes.wrong_hash
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=legacy runner hash mismatch"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: an SG-1000 Graphics I, Graphics II, text or multicolour picture that disagrees
# with the closed-form oracle with the TMS palette on any dot, or a runner hash over the headerless
# .sg that differs from the oracle digest. Every variant is compared through the public API on the SG
# machine and rejudged by the runner, so a renderer and the digest it prints are judged by one
# independent answer.
# Timeout: 10 s floor; the headerless image is static from frame 17, provisionally twice a measured run.
foreach(sg_variant IN ITEMS g1 g2 text multi)
  cogmaster_add_test(NAME fixtures.sg_modes.${sg_variant}.sg
    COMMAND ${CMAKE_COMMAND} -DCASE=legacy -DNAME=sg_modes_${sg_variant}
      -DVARIANT=${sg_variant} -DPROFILE=sg -DFRAMES=20 -DRUNNER=1
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/sg_modes_${sg_variant}.sg
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DORACLE=$<TARGET_FILE:cogmaster-test-legacy-fixture> -DRUN=$<TARGET_FILE:cogmaster-run>
      "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# The SG-1000 wrong-hash control: the g1 comparison with a digest that no frame has must be refused,
# so a comparator that accepts anything does not pass. The image digest itself is still checked.
set(sg_wrong_cmd ${CMAKE_COMMAND} -DCASE=legacy -DNAME=sg_modes_g1 -DVARIANT=g1 -DPROFILE=sg
  -DFRAMES=20 -DRUNNER=1 -DWRONG=1
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/sg_modes_g1.sg
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DORACLE=$<TARGET_FILE:cogmaster-test-legacy-fixture> -DRUN=$<TARGET_FILE:cogmaster-run>
  "-DEMULATOR=${fixtures_inner_emulator}" -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" sg_wrong_cmd "${sg_wrong_cmd}")
# Fault prevented: an SG-1000 digest comparator accepting a digest that no frame has.
cogmaster_add_test(NAME fixtures.sg_modes.wrong_hash
  COMMAND ${CMAKE_COMMAND} "-DCMD=${sg_wrong_cmd}" -DCODE=1 "-DREGEX=legacy runner hash mismatch"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: one of the six owned SG-1000 board images assembled to different bytes than the
# ones pinned (another assembler, a changed source, CRLF line endings), so the board tests would
# judge a different program than the one pinned.
# Timeout: 10 s floor; 2 x 0.01 s, six digest checks.
cogmaster_add_test(NAME fixtures.sg_board
  COMMAND ${CMAKE_COMMAND} -DCASE=sg_board_pins
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DDIR=${COGMASTER_FIXTURES_DIR}
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a fixture assembled to different bytes than the ones
# pinned (another assembler, a changed source, CRLF line endings), or a
# header checksum the runner's probe disagrees with.
# Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME fixtures.hello
  COMMAND ${CMAKE_COMMAND} -DCASE=image -DNAME=hello -DIMAGE=${COGMASTER_FIXTURES_DIR}/hello.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: the owned cheat comparison image assembled to different bytes
# than the ones pinned (another assembler, a changed source, CRLF line endings),
# so every cheat proof would compare against a different program than the one
# pinned, or a header checksum the runner's probe disagrees with.
# Timeout: 10 s floor; 2 x 0.01 s, two short runs, provisional.
cogmaster_add_test(NAME fixtures.cheat_compare
  COMMAND ${CMAKE_COMMAND} -DCASE=image -DNAME=cheat_compare -DIMAGE=${COGMASTER_FIXTURES_DIR}/cheat_compare.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: the owned work-RAM cheat fixture assembled to different bytes
# than the ones pinned (another assembler, a changed source, CRLF line endings),
# so the no-code baseline and the code-on pin would describe a different program
# than the one pinned, or a header checksum the runner's probe disagrees with.
# Timeout: 10 s floor; 2 x 0.01 s, two short runs, provisional.
cogmaster_add_test(NAME fixtures.cheat_ram
  COMMAND ${CMAKE_COMMAND} -DCASE=image -DNAME=cheat_ram -DIMAGE=${COGMASTER_FIXTURES_DIR}/cheat_ram.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: the owned interrupt-write fixture assembled to different bytes
# than the ones pinned (another assembler, a changed source, CRLF line endings),
# so the interrupt-write proof would run a different program than the one pinned,
# or a header checksum the runner's probe disagrees with.
# Timeout: 10 s floor; 2 x 0.01 s, two short runs, provisional.
cogmaster_add_test(NAME fixtures.cheat_xt
  COMMAND ${CMAKE_COMMAND} -DCASE=image -DNAME=cheat_xt -DIMAGE=${COGMASTER_FIXTURES_DIR}/cheat_xt.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a BIOS-shaped test image, its probe cartridge or one of the four bad images
# whose bytes drift from their pin (another assembler, a changed source, CRLF line endings), so
# the equivalence check would judge a different program than the one pinned.
# Timeout: 20 s floor; 2 x 0.06 s (windows-arm64), slowest of 9 runs, run 43074158512.
foreach(name IN LISTS bios_images)
  set(extension bin)
  if(name STREQUAL "bios_probe")
    set(extension sms)
  endif()
  cogmaster_add_test(NAME fixtures.bios_shape.pin.${name}
    COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=${name} -DIMAGE=${COGMASTER_FIXTURES_DIR}/${name}.${extension}
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 20)
endforeach()

# Fault prevented: the wait-for-interrupt image assembled to different bytes than the ones pinned (another
# assembler, a changed source, CRLF line endings), so the mailbox proof would judge a different program
# than the one pinned.
# Timeout: 20 s floor; 2 x 0.01 s, one digest check, provisional.
cogmaster_add_test(NAME fixtures.handoff_irq.pin
  COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=handoff_irq
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/handoff_irq.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: the Spider-Man timing image assembled to different bytes than the ones pinned (another
# assembler, a changed source, CRLF line endings), so the mailbox proof would judge a different program
# than the one pinned.
# Timeout: 20 s floor; 2 x 0.01 s, one digest check, provisional.
cogmaster_add_test(NAME fixtures.spiderman_shape.pin
  COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=spiderman_shape
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/spiderman_shape.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a fast-boot hand-off that drifts from the state the hand-off facts describe, a
# comparator that ignores a field silently, and a vacuous equivalence that passes because both
# sides came from the same constants. The probe cartridge and the owned BIOS-shaped image are
# passed as the built paths; the honest limit (the mechanism and the single source of constants,
# not what Sega's BIOS leaves behind) is stated in the test.
# Timeout: 20 s floor; 2 x 1.42 s (be32), slowest of 9 runs, run 43074158512.
cogmaster_add_test(NAME bios.equivalence
  COMMAND cogmaster-test-bios equivalence ${COGMASTER_FIXTURES_DIR}/bios_probe.sms
    ${COGMASTER_FIXTURES_DIR}/bios_shape.bin
  LABELS bios fixtures portable TIMEOUT 20)

# Fault prevented: a bad image (the top-of-RAM store left out, SP two bytes high, IM 0, or R2 $0E)
# that passes, or fails for another reason than the field the comparator names; the pattern is the
# comparator's own fixed failure line, which a missing file or a crash does not print.
# Timeout: 20 s floor; 2 x 0.21 s (be32), slowest of 9 runs, run 43074158512.
foreach(spec IN ITEMS bad_ram:ram bad_sp:z80_sp bad_im:z80_im bad_reg:vdp_reg)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 bad)
  list(GET spec 1 field)
  set(bad_cmd ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:cogmaster-test-bios> equivalence
    ${COGMASTER_FIXTURES_DIR}/bios_probe.sms ${COGMASTER_FIXTURES_DIR}/bios_shape_${bad}.bin)
  string(REPLACE ";" "$<SEMICOLON>" bad_cmd "${bad_cmd}")
  cogmaster_add_test(NAME bios.equivalence.${bad}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${bad_cmd}" -DCODE=1
      "-DREGEX=equivalence: differing fields \\[${field}\\]"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS bios fixtures portable TIMEOUT 20)
endforeach()

# Fault prevented: a fast-boot hand-off that looks complete from the state but never delivers the
# frame interrupt to a guest (the positive branch), and a marker reached after R1 IE0 is cleared
# and IM is 0 (the negative branch), which would mean the marker came from something other than
# the hand-off. At the phase base the positive branch fails because the hand-off supplies neither
# IE0 nor IM 1; after the core change it exits 0. The image sets no IM and no VDP register.
# Timeout: 20 s floor; two short runs of a 32 KiB image, provisional.
cogmaster_add_test(NAME bios.handoff.removed
  COMMAND cogmaster-test-bios removed ${COGMASTER_FIXTURES_DIR}/handoff_irq.sms
  LABELS bios fixtures portable TIMEOUT 20)

# Fault prevented: a BIOS boot whose first frame is the fast-boot frame (the BIOS never ran), a boot that differs
# between two runs, a fast boot that changes when the flag is merely spelled, and a label line that prints a constant
# or the digest of other bytes than the file's. Recognition of a known dump is proved by host.bios through the real
# identify path with an injected table, because no real dump may exist in the tree.
# Timeout: 20 s floor; 2 x 0.27 s (be32), slowest of 9 runs, run 43074158512.
cogmaster_add_test(NAME runner.bios.boot
  COMMAND ${CMAKE_COMMAND} -DCASE=bios_boot -DNAME=bios_probe -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_probe.sms
    -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_shape.bin -DOUT=${PROJECT_BINARY_DIR}/tests/bios-boot
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DRUN=$<TARGET_FILE:cogmaster-run>
    "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS portable runner TIMEOUT 20)

# Fault prevented: a fixture whose measurements are printed but never
# compared, so a core that pages the wrong bank passes. The image's digest is
# checked, then its mailbox records are judged against tests/diag/expected.csv.
set(fixtures_mailbox -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=sms-export)
set(fixtures_out ${PROJECT_BINARY_DIR}/tests/mailbox)
file(MAKE_DIRECTORY ${fixtures_out})

# Fault prevented: the synthetic no-cartridge BIOS assembled to different bytes than the ones
# pinned (another assembler, a changed source, CRLF line endings), so the probe and picture proofs
# would judge a different program than the one pinned.
# Timeout: 20 s floor; 2 x 0.06 s (windows-arm64), slowest of 9 runs, run 43074158512.
cogmaster_add_test(NAME fixtures.bios_nocart.pin
  COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=bios_nocart
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: the synthetic paged BIOS assembled to different bytes than the ones pinned
# (another assembler, a changed source, CRLF line endings), so the paging, picture and sound proofs
# would judge a different program than the one pinned.
# Timeout: 20 s floor; two digest checks, provisional.
foreach(banks IN ITEMS 128 256)
  cogmaster_add_test(NAME fixtures.bios_paged.pin.${banks}
    COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=bios_paged_${banks}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 20)
endforeach()

# Fault prevented: a no-cartridge probe that reads a driven byte where the slot is empty, or a
# mailbox that never shows running before done, so the slot answers would be judged from a fixture
# that never ran. The run names the SMS 2 machine explicitly, because probe (a) relies on its
# cartridge/BIOS AND; the judge compares the four records with tests/diag/expected.csv.
# Timeout: 10 s floor; 2 x 0.05 s, one 60-frame run, provisional.
cogmaster_add_test(NAME fixtures.bios_nocart.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=bios_nocart
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
    -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
    -DMACHINE=sms -DFRAMES=60 -DPORT1=pad -DWANT_RECORDS=4
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/bios_nocart.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a BIOS-only picture or sound that drifts from its pin, a picture that becomes
# the test card or the fast-boot field, and a silent image passing as sounding.
# Timeout: 20 s floor; 2 x 0.06 s, three 60-frame runs, provisional.
cogmaster_add_test(NAME fixtures.bios_nocart.hash
  COMMAND ${CMAKE_COMMAND} -DCASE=nocart_hash -DNAME=bios_nocart
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
    -DEXPECTED_HASH=098e36c5b7a0b9521d0951ec26c280933a5d1c4b6ccb1acbb384fa35d1798cb9
    -DTESTCARD=${COGMASTER_TESTCARD_SHA256_SMS}
    -DCHECK=${PROJECT_SOURCE_DIR}/tests/cmake/check_hash.cmake
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
cogmaster_add_test(NAME fixtures.bios_nocart.audio
  COMMAND ${CMAKE_COMMAND} -DCASE=audio_pin -DNAME=bios_nocart
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
    -DFRAMES=60 -DMACHINE=sms
    "-DPIN=audio-transitions 60 count 1745 sha256 9f45d456b7d171334ebbedeff86a49667fd6d7234be5395560cf0d3e2d695f82"
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: the no-cartridge path being absent while the picture comparison still passes.
# The fast-boot no-content picture equals the BIOS-only picture exactly when the BIOS never ran, so
# the control must fail with its named message; the testcard control proves the other inequality can
# fail too. The test-card pin is passed in because a script-mode run does not include
# tests/testcard_pins.cmake; EXPECTED stays the built-image digest file the script prelude reads.
set(nocart_control_base ${CMAKE_COMMAND} -DCASE=nocart_control -DNAME=bios_nocart
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}")
set(nocart_control_absent ${nocart_control_base} -DMODE=absent -DFORCE=absent
  -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" nocart_control_absent "${nocart_control_absent}")
# Timeout: 20 s floor; 2 x 0.06 s, two 60-frame runs, provisional.
cogmaster_add_test(NAME fixtures.bios_nocart.control.absent
  COMMAND ${CMAKE_COMMAND} "-DCMD=${nocart_control_absent}" -DCODE=1
    "-DREGEX=the fast-boot no-content picture equals the BIOS-only picture"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 20)
set(nocart_control_testcard ${nocart_control_base} -DMODE=testcard -DFORCE=testcard
  -DTESTCARD=${COGMASTER_TESTCARD_SHA256_SMS} -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" nocart_control_testcard "${nocart_control_testcard}")
# Timeout: 20 s floor; 2 x 0.06 s, one 60-frame run, provisional.
cogmaster_add_test(NAME fixtures.bios_nocart.control.testcard
  COMMAND ${CMAKE_COMMAND} "-DCMD=${nocart_control_testcard}" -DCODE=1
    "-DREGEX=the picture equals the test-card pin"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: the synthetic Game Gear BIOS or cartridge assembled to different bytes than the
# ones pinned (another assembler, a changed source, CRLF line endings), so the hand-off, picture and
# lock-up proofs would judge a different program than the one pinned.
# Timeout: 20 s floor; two digest checks, provisional.
cogmaster_add_test(NAME fixtures.bios_gg.pin
  COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=bios_gg
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
cogmaster_add_test(NAME fixtures.bios_gg.cart_pin
  COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=bios_gg_cart
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_gg_cart.gg
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a Game Gear hand-off that never reaches the cartridge, a header byte or hand-off
# value read from the core instead of the documented flow, or a mailbox that never completes. The
# BIOS records 01 with the header byte, 02 with $A8 and the cartridge records 03; the judge compares
# all three with tests/diag/expected.csv under the gg profile.
# Timeout: 20 s floor; one 120-frame run, provisional.
cogmaster_add_test(NAME fixtures.bios_gg.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=bios_gg_cart -DROM=bios_gg
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_gg_cart.gg
    -DCART=${COGMASTER_FIXTURES_DIR}/bios_gg_cart.gg
    -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
    -DMACHINE=gg -DFRAMES=120 -DPROFILE=gg -DWANT_RECORDS=3
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/bios_gg.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a no-cartridge Game Gear boot that faults on the header read, enables the display,
# or never seals the mailbox. The BIOS records 01 with $FF and 02 with zero, then done; the judge
# compares both with tests/diag/expected.csv under the gg profile.
# Timeout: 20 s floor; one 120-frame run, provisional.
cogmaster_add_test(NAME fixtures.bios_gg.nocart.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=bios_gg -DROM=bios_gg_nocart
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
    -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
    -DMACHINE=gg -DFRAMES=120 -DPROFILE=gg -DWANT_RECORDS=2
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/bios_gg_nocart.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: the license screen and the cartridge's first frame drifting from their pins, the
# two becoming the same picture, the cartridge's first frame through the BIOS becoming its fast-boot
# frame, and the no-cartridge picture moving or becoming the test card. The pins are measured
# literals, never derived from the core here; the control substitutes the license hash for the
# cartridge hash and must fail with its named message.
# Timeout: 20 s floor; six short runs, provisional.
set(bios_gg_hash_base ${CMAKE_COMMAND} -DCASE=bios_gg_hash -DNAME=bios_gg
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DCART=${COGMASTER_FIXTURES_DIR}/bios_gg_cart.gg
  -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
  -DLICENSE_FRAMES=4 -DCART_FRAMES=16
  -DEXPECTED_HASH=3d5aa604dbf5b0c5662fcb82a7efbcbd5fa3f4212e55138bb8915ded854aede5
  -DCART_HASH=b22cdf1312d06fa360fb3adc9b406788a435e7ec55d61baa9313e1a568f5fd8a
  -DTESTCARD=${COGMASTER_TESTCARD_SHA256_GG}
  -DCHECK=${PROJECT_SOURCE_DIR}/tests/cmake/check_hash.cmake
  -DRUN=$<TARGET_FILE:cogmaster-run>)
cogmaster_add_test(NAME fixtures.bios_gg.hash
  COMMAND ${bios_gg_hash_base} "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
set(bios_gg_hash_control ${bios_gg_hash_base} -DFORCE=equal
  "-DEMULATOR=${fixtures_inner_emulator}" -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" bios_gg_hash_control "${bios_gg_hash_control}")
# Timeout: 20 s floor; one forced run, provisional.
cogmaster_add_test(NAME fixtures.bios_gg.control.handoff
  COMMAND ${CMAKE_COMMAND} "-DCMD=${bios_gg_hash_control}" -DCODE=1
    "-DREGEX=the license screen and the cartridge's first frame are the same picture"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: the no-cartridge Game Gear picture drifting from its pin while staying static.
# The frame 60 hash is a measured literal checked by the shared comparator, and it must differ from
# the Game Gear test card and the fast-boot no-content picture.
# Timeout: 20 s floor; three 60-frame runs, provisional.
cogmaster_add_test(NAME fixtures.bios_gg.nocart.hash
  COMMAND ${CMAKE_COMMAND} -DCASE=nocart_hash -DNAME=bios_gg
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
    -DMACHINE=gg
    -DEXPECTED_HASH=7e36bec0af80ff78cd2cba3643b862a6c0e3ec56e52acabe92b246dcd6ad4816
    -DTESTCARD=${COGMASTER_TESTCARD_SHA256_GG}
    -DCHECK=${PROJECT_SOURCE_DIR}/tests/cmake/check_hash.cmake
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a bios_paged CSV row tuned to the core rather than derived from the page rule.
# The closed form recomputes every value and the record count from the page count alone.
# Timeout: 10 s floor; one CSV read and arithmetic, provisional.
cogmaster_add_test(NAME fixtures.bios_paged.closed_form
  COMMAND ${CMAKE_COMMAND} -DCASE=bios_paged_closed_form
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# Fault prevented: a paging record missing, duplicated or wrong, or a $FF mask or fixed-first-KiB
# record that disagrees with the page rule. The run names the SMS 2 machine and stops on the done
# status; the judge compares every record with tests/diag/expected.csv.
# Timeout: 10 s floor; 2 x 0.06 s, one 60-frame run, provisional.
foreach(spec IN ITEMS 128:29 256:53)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 banks)
  list(GET spec 1 records)
  cogmaster_add_test(NAME fixtures.bios_paged.mailbox.${banks}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=bios_paged_${banks}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin
      -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin
      -DMACHINE=sms -DFRAMES=60 -DWANT_RECORDS=${records}
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/bios_paged_${banks}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
# Fault prevented: a paged picture that drifts from its pin, becomes the test card or the fast-boot
# field, or becomes the 8 KiB control. The two frame pins and the 8 KiB control pin are measured
# literals; the picture is the fixture's solid backdrop, never derived from the core.
# Timeout: 20 s floor; 2 x 0.06 s, three 60-frame runs, provisional.
set(bios_paged_hash_128 cd7ccc932b91ab33324beadc19bef3e23e78995174e2051f273bb8d946132de2)
set(bios_paged_hash_256 cd7ccc932b91ab33324beadc19bef3e23e78995174e2051f273bb8d946132de2)
foreach(banks IN ITEMS 128 256)
  cogmaster_add_test(NAME fixtures.bios_paged.hash.${banks}
    COMMAND ${CMAKE_COMMAND} -DCASE=nocart_hash -DNAME=bios_paged_${banks}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin
      -DEXPECTED_HASH=${bios_paged_hash_${banks}}
      -DTESTCARD=${COGMASTER_TESTCARD_SHA256_SMS}
      -DDISTINCT=098e36c5b7a0b9521d0951ec26c280933a5d1c4b6ccb1acbb384fa35d1798cb9
      -DCHECK=${PROJECT_SOURCE_DIR}/tests/cmake/check_hash.cmake
      -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 20)
endforeach()
# Fault prevented: a paged image whose sound drifts from its pin, or a silent image passing as
# sounding. The audio-transitions lines are measured literals, never derived from the image here.
# Timeout: 20 s floor; 2 x 0.06 s, two 60-frame runs, provisional.
set(bios_paged_audio_128 "audio-transitions 60 count 1759 sha256 0d092bc048884e9d7e84419dfbcf83fb8ce21d0294f23ff9346d8092c9fec85f")
set(bios_paged_audio_256 "audio-transitions 60 count 1758 sha256 3e9b6eed2b957d33df81be67065e40822cd5ebc365aba16dda4ac0e53fc3b6b1")
foreach(banks IN ITEMS 128 256)
  cogmaster_add_test(NAME fixtures.bios_paged.audio.${banks}
    COMMAND ${CMAKE_COMMAND} -DCASE=audio_pin -DNAME=bios_paged_${banks}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_paged_${banks}.bin
      -DFRAMES=60 -DMACHINE=sms "-DPIN=${bios_paged_audio_${banks}}"
      -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 20)
endforeach()
foreach(variant IN ITEMS baseline start)
  set(input "")
  if(variant STREQUAL "start")
    set(input -DINPUT=${PROJECT_BINARY_DIR}/tests/play-gg.input)
  endif()
  cogmaster_add_test(NAME fixtures.boot_to_play.gg.mailbox.${variant}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=boot_to_play_gg
      -DPROFILE=${variant} ${input}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.gg -DFRAMES=14
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/boot_to_play_gg.${variant}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
# Fault prevented: input measurements with invalid mailbox CRC or missing records.
cogmaster_add_test(NAME fixtures.boot_to_play.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=boot_to_play
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/boot_to_play.sms -DFRAMES=20
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/boot_to_play.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# Fault prevented: a PSG script whose frame or write counters drift, or an image that is not
# the one pinned, so the sound hashes over it would judge a different program.
# Timeout: 10 s floor; 0.05 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fixtures.psg_sweep
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=psg_sweep
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/psg_sweep.sms -DFRAMES=300
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/psg_sweep.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable psg TIMEOUT 10)
# The Game Gear image is the same table with the port $06 entries, judged by the same rows under
# the gg profile.
# Timeout: 10 s floor; 0.05 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fixtures.psg_sweep.gg
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=psg_sweep_gg -DROM=psg_sweep -DPROFILE=gg
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/psg_sweep.gg -DFRAMES=300
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/psg_sweep_gg.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable psg TIMEOUT 10)
# Fault prevented: an FM unit that the fixture's own detection routine finds where no unit
# exists, or misses where one is attached, or a script whose frame or write counters drift, so
# the FM hashes over it would judge a different program. The Japanese console carries the unit;
# the export console and the Game Gear (running the same image) do not, and the same script runs
# on all three.
# Timeout: 10 s floor; 0.05 s slowest local run, no hosted run yet, so provisional.
foreach(profile IN ITEMS sms-japan sms-export gg)
  if(profile STREQUAL "sms-japan")
    set(args -DMACHINE=sms -DREGION=ntsc-j)
  elseif(profile STREQUAL "sms-export")
    set(args -DMACHINE=sms -DREGION=ntsc-u)
  else()
    set(args -DMACHINE=gg)
  endif()
  cogmaster_add_test(NAME fixtures.fm_sweep.${profile}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=fm_sweep ${args} -DPROFILE=${profile}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/fm_sweep.sms -DFRAMES=300
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/fm_sweep.${profile}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures fm portable TIMEOUT 10)
endforeach()
# Fault prevented: the Japan header variant of fm_sweep assembled to other bytes than the pinned ones
# (another assembler, a changed header.inc), which would leave the library judge's admitted image stale.
# Timeout: 20 s floor; 2 x 0.06 s, slowest of 9 runs, run 43126677381.
cogmaster_add_test(NAME fixtures.fm_sweep_jp.pin
  COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=fm_sweep_jp -DIMAGE=${COGMASTER_FIXTURES_DIR}/fm_sweep_jp.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
# Fault prevented: a detection routine that is only proven through the runner's default unit
# setting. The same built image runs on an export console with the unit switched on (it must find
# it) and on a Japanese console with the unit switched off (it must not), reading the mailbox
# through cogmaster_peek as the runner does.
# Timeout: 10 s floor; 0.1 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fm.detect
  COMMAND cogmaster-test-fm detect ${COGMASTER_FIXTURES_DIR}/fm_sweep.sms
  LABELS fm portable TIMEOUT 10)
# Timeout: 10 s floor; 2 x 0.02 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME fixtures.mapper_sega
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=mapper_sega
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/mapper_sega.sms -DFRAMES=120
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/mapper_sega.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# The Codemasters board has no TMR SEGA header to name the machine.
# Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME fixtures.mapper_codemasters
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=mapper_codemasters -DMACHINE=sms
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/mapper_codemasters.sms -DFRAMES=120
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/mapper_codemasters.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# Fault prevented: a Korean-family board that pages the wrong bank, does not wrap, or answers the
# Sega registers other than as documented, or an image the scan sends to another board.
foreach(board IN ITEMS korean zemina hes_4pak)
  # Timeout: 10 s floor; 0.02 s slowest local run, no hosted run yet, so provisional.
  cogmaster_add_test(NAME fixtures.mapper_${board}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=mapper_${board} -DMACHINE=sms
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/mapper_${board}.sms -DFRAMES=120
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/mapper_${board}.txt
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
# Fault prevented: a Korean-family image the scan does not find, or finds as another board, with
# no header and no setting: each of the three must print board_source=heuristic and its own name.
set(fixtures_probe -DCASE=probe -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DNAME=mapper_korean -DIMAGE=${COGMASTER_FIXTURES_DIR}/mapper_korean.sms
  -DDIR=${COGMASTER_FIXTURES_DIR} -DBOARDS=korean,zemina,hes_4pak -DRUN=$<TARGET_FILE:cogmaster-run>)
# Timeout: 10 s floor; 0.02 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fixtures.korean_probe
  COMMAND ${CMAKE_COMMAND} ${fixtures_probe} "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# Fault prevented: a probe check that passes whatever board_source the runner prints. The same
# case expects database, which the scan never reports for these images, and must fail naming it.
string(REPLACE ";" "\;" fixtures_probe_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
set(cmd ${CMAKE_COMMAND} ${fixtures_probe} "-DEMULATOR=${fixtures_probe_emulator}" -DSOURCE=database
  -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
# Timeout: 10 s floor; 0.02 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fixtures.korean_probe_control
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=korean_probe: board_source"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)
set_tests_properties(fixtures.korean_probe_control PROPERTIES DEPENDS fixtures.korean_probe)
# The owned 512 KiB Janggun fixture: a mailbox run at 120 frames on the SMS, judged against the
# sweep rows in tests/diag/expected.csv, and a probe that names board 12 by the scan with no header.
# The .bin body's file name differs from its board name, so the probe entry is name:file.
# Timeout: 10 s floor; the sweep is bounded at 256 register values.
cogmaster_add_test(NAME fixtures.janggun
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=janggun -DMACHINE=sms
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/janggun.bin -DFRAMES=120
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/janggun.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
set(fixtures_janggun_probe -DCASE=probe -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DNAME=janggun -DIMAGE=${COGMASTER_FIXTURES_DIR}/janggun.bin
  -DDIR=${COGMASTER_FIXTURES_DIR} -DBOARDS=janggun:janggun.bin -DRUN=$<TARGET_FILE:cogmaster-run>)
# Timeout: 10 s floor; 0.02 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fixtures.janggun_probe
  COMMAND ${CMAKE_COMMAND} ${fixtures_janggun_probe} "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# The owned 512 KiB Seo Jin fixture: a mailbox run at 120 frames on the SMS, judged against the
# sweep rows in tests/diag/expected.csv, and a probe that names board 13 by the scan with no
# header. The .bin body's file name differs from its board name, so the probe entry is name:file.
# Timeout: 10 s floor; the sweep is bounded at eleven records.
cogmaster_add_test(NAME fixtures.seojin
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=seojin -DMACHINE=sms
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/seojin.bin -DFRAMES=120
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/seojin.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
set(fixtures_seojin_probe -DCASE=probe -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DNAME=seojin -DIMAGE=${COGMASTER_FIXTURES_DIR}/seojin.bin
  -DDIR=${COGMASTER_FIXTURES_DIR} -DBOARDS=seojin:seojin.bin -DRUN=$<TARGET_FILE:cogmaster-run>)
# Timeout: 10 s floor; 0.02 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fixtures.seojin_probe
  COMMAND ${CMAKE_COMMAND} ${fixtures_seojin_probe} "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# The owned 1 MiB 188-in-1 fixture: a mailbox run at 120 frames on the SMS, judged against the
# sweep rows in tests/diag/expected.csv, a probe that names korean_188in1 by the scan with no
# header, and a menu path pinned by a frame hash with a released-button control. The .bin body's
# file name differs from its board name, so the probe entry is name:file.
# Timeout: 10 s floor; the sweep is bounded at 256 base values.
cogmaster_add_test(NAME fixtures.korean_188
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=korean_188 -DMACHINE=sms
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/korean_188.bin -DFRAMES=120
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/korean_188.txt
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
set(fixtures_korean_188_probe -DCASE=probe -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DNAME=korean_188 -DIMAGE=${COGMASTER_FIXTURES_DIR}/korean_188.bin
  -DDIR=${COGMASTER_FIXTURES_DIR} -DBOARDS=korean_188in1:korean_188.bin -DRUN=$<TARGET_FILE:cogmaster-run>)
# Timeout: 10 s floor; 0.02 s slowest local run, no hosted run yet, so provisional.
cogmaster_add_test(NAME fixtures.korean_188_probe
  COMMAND ${CMAKE_COMMAND} ${fixtures_korean_188_probe} "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# The 188-in-1 menu's input scripts: exactly COGMASTER_KOREAN_188_MENU_FRAMES records each, the
# first holding button 1 (p1 bit 4) or released. Every line is the runner's full 35-byte form; a
# shorter line exits 2. Written with Unix line ends on every host.
set(korean_188_menu_held "")
set(korean_188_menu_released "")
foreach(frame RANGE 1 ${COGMASTER_KOREAN_188_MENU_FRAMES})
  if(frame EQUAL 1)
    set(p1_held 10)
  else()
    set(p1_held 00)
  endif()
  string(APPEND korean_188_menu_held "p1=${p1_held} p2=00 pause=0 reset=0 start=0\n")
  string(APPEND korean_188_menu_released "p1=00 p2=00 pause=0 reset=0 start=0\n")
endforeach()
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/korean_188_menu_held.input
  CONTENT "${korean_188_menu_held}" NEWLINE_STYLE UNIX @ONLY)
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/korean_188_menu_released.input
  CONTENT "${korean_188_menu_released}" NEWLINE_STYLE UNIX @ONLY)

# Fault prevented: a menu that draws nothing (the held frame equals the boot field) or a control
# that does not fail (the released-button frame accepted against the held-button pin).
# Timeout: 20 s floor; two 10-frame runs of a 1 MiB image, provisional.
cogmaster_add_test(NAME fixtures.korean_188.menu
  COMMAND ${CMAKE_COMMAND} -DCASE=menu_single -DNAME=korean_188
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/korean_188.bin
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DMACHINE=sms
    -DINPUT=${PROJECT_BINARY_DIR}/tests/korean_188_menu_held.input
    -DINPUT_RELEASED=${PROJECT_BINARY_DIR}/tests/korean_188_menu_released.input
    -DPIN=${COGMASTER_KOREAN_188_MENU_SHA256}
    -DFRAMES=${COGMASTER_KOREAN_188_MENU_FRAMES}
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
# Fault prevented: unjudged guest counter/IRQ/status measurements.
foreach(tv IN ITEMS ntsc pal)
  set(region ntsc-u)
  if(tv STREQUAL "pal")
    set(region pal)
  endif()
  foreach(height IN ITEMS 192 224 240)
    cogmaster_add_test(NAME fixtures.vdp_lines.mailbox.${tv}.${height}
      COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=vdp_lines_${height}
        -DREGION=${region} -DPROFILE=${tv}
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_lines_${height}.sms -DFRAMES=30
        -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
        -DOUT=${fixtures_out}/vdp_lines.${tv}.${height}.txt -P ${CMAKE_CURRENT_LIST_FILE}
      LABELS fixtures portable TIMEOUT 10)
  endforeach()
endforeach()

# Fault prevented: a VDP timing record that is measured but never judged, an H counter sampled
# at the wrong point in the handler, a record the profile cannot measure reading as a value, and
# a count field that disagrees with the sixteen written records. The image seals at frame 30
# inside a 40-frame run; the Pause script presses at frame 20, so 0A and 0B are valid.
# Timeout: 20 s floor; provisional until measured.
cogmaster_add_test(NAME fixtures.vdp_timing.mailbox.sms2
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=vdp_timing_sms2
    -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DPROFILE=ntsc
    -DINPUT=${pause_input} -DWANT_RECORDS=16
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms2.sms -DFRAMES=40
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/vdp_timing_sms2.mailbox.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a profile whose VDP timing records are not judged against their own rows,
# a record marked valid without its stimulus, and the SMS1 zoom slot record (07) reading as a
# value on a profile that has no such rule. The SMS1 and Japanese runs take the 40-frame Pause
# script, so 0A and 0B are valid; the Game Gear has no Pause NMI, so its 07-0B are invalid and
# its page 2 has zero valid records. Timeout: 20 s floor; provisional until measured.
cogmaster_add_test(NAME fixtures.vdp_timing.mailbox.sms1
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=vdp_timing_sms1
    -DMACHINE=sms1 -DVIDEO=sms -DPROFILE=ntsc
    -DINPUT=${pause_input} -DWANT_RECORDS=16
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms1.sms -DFRAMES=40
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/vdp_timing_sms1.mailbox.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
cogmaster_add_test(NAME fixtures.vdp_timing.mailbox.sms-jp
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=vdp_timing_jp
    -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-j -DPROFILE=ntsc
    -DINPUT=${pause_input} -DWANT_RECORDS=16
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_jp.sms -DFRAMES=40
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/vdp_timing_jp.mailbox.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
cogmaster_add_test(NAME fixtures.vdp_timing.mailbox.gg
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=vdp_timing_gg
    -DMACHINE=gg -DVIDEO=sms -DPROFILE=ntsc -DWANT_RECORDS=16
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_gg.gg -DFRAMES=40
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/vdp_timing_gg.mailbox.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: an unbounded legacy render loop that a guest can hang. The hostile guest fills
# VRAM with deterministic garbage and cycles the legacy mode nibble every frame; every run must
# finish its 60 declared frames and print their digest inside the test's timeout, so a loop that
# does not terminate fails by timing out rather than passing. The native Game Gear is excluded:
# its legacy modes fault, so it does not reach the span.
# Timeout: 10 s floor; 2 x 0.05 s, slowest of three runs on the local ci preset, 2026-12-18
# (sms1 0.04 s, sms2 0.05 s, sms-jp 0.05 s, gg-sms 0.04 s).
foreach(spec IN ITEMS "sms1|sms1|sms1|sms|ntsc-u|sms" "sms2|sms2|sms|sms|ntsc-u|sms"
    "sms-jp|jp|sms|sms|ntsc-j|sms" "gg-sms|gg_sms|gg|sms|ntsc-u|gg")
  string(REPLACE "|" ";" spec "${spec}")
  list(GET spec 0 hostile_test)
  list(GET spec 1 hostile_build)
  list(GET spec 2 hostile_machine)
  list(GET spec 3 hostile_video)
  list(GET spec 4 hostile_region)
  list(GET spec 5 hostile_ext)
  cogmaster_add_test(NAME fixtures.vdp_timing.hostile.${hostile_test}
    COMMAND ${CMAKE_COMMAND} -DCASE=hostile -DNAME=vdp_timing_hostile_${hostile_build}
      -DMACHINE=${hostile_machine} -DVIDEO=${hostile_video} -DREGION=${hostile_region}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_hostile_${hostile_build}.${hostile_ext}
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# Fault prevented: a legacy sprite engine that draws a wrong dot in any of the 20 scenarios, on either of
# the two frames each is on screen, on any of the three profiles, or a runner hash of the last scenario's
# picture (frame 47, then held) that differs from the oracle's digest. One run steps through the whole list
# and compares every dot through the public API; the runner hash is a second, independent judgement of the
# same picture. The status records are judged by the mailbox tests below.
# Timeout: 10 s floor; 2 x 1.24 s (sms2 on be32), slowest of 1 run (9 lanes), run 43562888383.
foreach(legacy_profile IN ITEMS sms1 sms2 gg_sms)
  cogmaster_add_test(NAME fixtures.legacy_sprites.${legacy_profile}
    COMMAND ${CMAKE_COMMAND} -DCASE=legacy -DNAME=legacy_sprites -DVARIANT=sprites
      -DPROFILE=${legacy_profile} -DCOMPARE=all -DSCENARIO=20 -DFRAMES=47 -DRUNNER=1
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/legacy_sprites.sms
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DORACLE=$<TARGET_FILE:cogmaster-test-legacy-fixture> -DRUN=$<TARGET_FILE:cogmaster-run>
      "-DEMULATOR=${fixtures_emulator}" -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
# Fault prevented: sprite status flags that are measured by the guest but never judged: the fifth sprite
# flag with its index, the coincidence flag, the end-of-list Y value, the early clock, both sizes and
# magnification, and the tail read of a line, where the fifth index must survive a status read between the
# scan of the line and its first dot. Every record is judged against its row in tests/diag/expected.csv,
# which legacy_status computes, on the Master System 1, the Master System 2 and the Game Gear in Master
# System video mode.
# Timeout: 10 s floor; 2 x 0.44 s (the three profiles), slowest of 1 run (9 lanes), run 43562888383.
foreach(spec IN ITEMS sms1:sms1 sms2:sms gg_sms:gg)
  string(REPLACE ":" ";" spec "${spec}")
  list(GET spec 0 legacy_profile)
  list(GET spec 1 legacy_machine)
  cogmaster_add_test(NAME fixtures.legacy_sprites.mailbox.${legacy_profile}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=legacy_sprites -DMACHINE=${legacy_machine}
      -DVIDEO=sms -DREGION=ntsc-u -DPROFILE=${legacy_profile}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/legacy_sprites.sms -DFRAMES=200
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/legacy_sprites.${legacy_profile}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# Fault prevented: an SC-3000 whose work RAM is 1 KiB, split or mirrored on the wrong period,
# measured by the guest but never judged. The eight bases, the aliased base 0 and the second
# KiB's first byte are judged against the closed-form rows in tests/diag/expected.csv. The same
# bytes run as SG-1000, whose every address masks to offset 0, so the control reads $B1 at $C000
# where the SC-3000 reads the last aliased byte: a core that answers 2 KiB to the SG-1000 fails.
# Timeout: 20 s floor; 2 x 0.05 s, two 20-frame runs, provisional.
cogmaster_add_test(NAME fixtures.sc3000_ram.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sc3000_ram -DMACHINE=sc3000
    -DPROFILE=sc3000 -DFRAMES=20 -DWANT_RECORDS=11
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sc3000_ram.sg
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/sc3000_ram.sc3000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
cogmaster_add_test(NAME fixtures.sc3000_ram.control
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sc3000_ram -DMACHINE=sg1000
    -DPROFILE=sg1000-control -DFRAMES=20 -DWANT_RECORDS=11
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sc3000_ram.sg
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/sc3000_ram.sg1000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a Megacart latch, block formula or 32 KiB window that is right for one value and
# wrong for another, or a power-on block other than 127. The 4 MiB image's digest is checked against
# tests/built/expected.txt, then its 256-value OUT sweep reports the power-on block, the D5/D6/D7
# stamp relations, the distinct-block and per-half counts and the $A5 top-of-image marker. Every
# record is judged against the stamp-relational rows in tests/diag/expected.csv; the oracle never
# recomputes the block formula. The --save-dir leg fails if the board's NONE persistence writes a
# .srm file.
# Timeout: 30 s floor; one 8-frame run of a 4 MiB image (the mailbox reads done at frame 5), provisional.
cogmaster_add_test(NAME fixtures.megacart_4m.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=megacart_4m -DMACHINE=sc3000
    -DPROFILE=sc3000 -DFRAMES=8 -DWANT_RECORDS=8
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/megacart_4m.bin
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DSAVE_DIR=${fixtures_out}/megacart_save
    -DOUT=${fixtures_out}/megacart_4m.sc3000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 30)

# Fault prevented: a MkII Multicart latch, block formula or 32 KiB window that is right for one value
# and wrong for another, or a power-on block other than 63. The 2 MiB image's digest is checked
# against tests/built/expected.txt, then its 256-value OUT sweep reports the power-on block, the
# D7-enable/D5-unconnected/D6-half stamp relations, the distinct-block and per-half counts and the
# $5A top-of-image marker. Every record is judged against the stamp-relational rows in
# tests/diag/expected.csv; the oracle never recomputes the block formula. The --save-dir leg fails if
# the board's NONE persistence writes a .srm file.
# Timeout: 30 s floor; one 8-frame run of a 2 MiB image (the mailbox reads done at frame 5), provisional.
cogmaster_add_test(NAME fixtures.multicart_2m.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=multicart_2m -DMACHINE=sc3000
    -DPROFILE=sc3000 -DFRAMES=8 -DWANT_RECORDS=8
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/multicart_2m.bin
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DSAVE_DIR=${fixtures_out}/multicart_save
    -DOUT=${fixtures_out}/multicart_2m.sc3000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 30)

# Fault prevented: a Card Catcher window that answers the image at $8000-$BFFF instead of $FF, a
# card window that stops before $7FFF, a register that latches a write, or a board that shadows the
# console's work RAM. The image's SHA-1 is checked at build against its fact row and its digest is
# registered in tests/built/expected.txt; its eight records then report $0000, $7FFF, the three $FF
# bytes, the two unchanged write-backs and the work-RAM round-trip. Every record is judged against
# the rows in tests/diag/expected.csv.
# Timeout: 20 s floor; one 8-frame run of a 64 KiB image, provisional.
cogmaster_add_test(NAME fixtures.cardcatcher.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=cardcatcher -DMACHINE=sg1000
    -DPROFILE=sg1000 -DFRAMES=8 -DWANT_RECORDS=8
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/cardcatcher.bin
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/cardcatcher.sg1000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a BASIC Level 3 window that answers ROM instead of the board's 32 KiB of RAM, a
# window whose two 16 KiB halves are the console's 2 KiB mirror, a window that stops before $FFFF,
# or a board that runs the image as ROM-only. The image's digest is registered in
# tests/built/expected.txt; its eight records then report the ROM window's two edge bytes, the four
# RAM round-trips and the two independence pairs. Every record is judged against the rows in
# tests/diag/expected.csv.
# Timeout: 20 s floor; one 8-frame run of a 32 KiB image, provisional.
cogmaster_add_test(NAME fixtures.basic3.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=basic3 -DMACHINE=sc3000
    -DPROFILE=sc3000 -DFRAMES=8 -DWANT_RECORDS=8
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/basic3.bin
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/basic3.sc3000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: an 8 KiB window that is read-only or stops before $9FFF, a window that reaches
# $A000-$BFFF or masks by the console's 2 KiB, a ROM arm that answers $FF instead of mirroring, or a
# board that shadows the console's work RAM at $C000-$FFFF. The image's digest is registered in
# tests/built/expected.txt; its eight records then report the ROM window's two bytes, the two RAM
# round-trips, the 8 KiB independence pair, the ROM's non-write, the work-RAM round-trip and the
# console's 2 KiB mirror pair. Every record is judged against the rows in tests/diag/expected.csv.
# Timeout: 20 s floor; one 8-frame run of a 32 KiB image, provisional.
cogmaster_add_test(NAME fixtures.music_editor.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=music_editor -DMACHINE=sc3000
    -DPROFILE=sc3000 -DFRAMES=8 -DWANT_RECORDS=8
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/music_editor.bin
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/music_editor.sc3000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
# The two-entry menu's input scripts: exactly COGMASTER_MEGACART_MENU_FRAMES
# records each, the first holding button 1 (block 0) or button 2 (block 64) and
# every later record released. Every line is the runner's full 35-byte form; a
# shorter line exits 2. Written with Unix line ends on every host.
set(megacart_menu_block0 "")
set(megacart_menu_block64 "")
foreach(frame RANGE 1 ${COGMASTER_MEGACART_MENU_FRAMES})
  if(frame EQUAL 1)
    set(p1_block0 10)
    set(p1_block64 20)
  else()
    set(p1_block0 00)
    set(p1_block64 00)
  endif()
  string(APPEND megacart_menu_block0 "p1=${p1_block0} p2=00 pause=0 reset=0 start=0\n")
  string(APPEND megacart_menu_block64 "p1=${p1_block64} p2=00 pause=0 reset=0 start=0\n")
endforeach()
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/megacart_menu_block0.input
  CONTENT "${megacart_menu_block0}" NEWLINE_STYLE UNIX @ONLY)
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/megacart_menu_block64.input
  CONTENT "${megacart_menu_block64}" NEWLINE_STYLE UNIX @ONLY)

# Fault prevented: a selection that draws the wrong block (block 0 and block 64
# sharing one pin), a display-off menu that passes vacuously (the block-0 frame
# equals the boot-frame pin), or a wrong-selection control that does not fail
# (block 64 accepted against block 0's pin). The two input files hold exactly
# COGMASTER_MEGACART_MENU_FRAMES records, each the runner's full 35-byte form.
# Timeout: 30 s floor; four 10-frame runs of a 4 MiB image, provisional.
cogmaster_add_test(NAME fixtures.megacart_4m.menu
  COMMAND ${CMAKE_COMMAND} -DCASE=menu -DNAME=megacart_4m
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/megacart_4m.bin
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -DINPUT0=${PROJECT_BINARY_DIR}/tests/megacart_menu_block0.input
    -DINPUT64=${PROJECT_BINARY_DIR}/tests/megacart_menu_block64.input
    -DPIN0=${COGMASTER_MEGACART_MENU_BLOCK0_SHA256}
    -DPIN64=${COGMASTER_MEGACART_MENU_BLOCK64_SHA256}
    -DBOOT_PIN=${COGMASTER_BOOT_FRAME_SHA256_SMS}
    -DFRAMES=${COGMASTER_MEGACART_MENU_FRAMES}
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 30)

# The sc3000_ppi fixture reads the pair once a frame. This script walks one pad bit at a time on
# port 1 (frames 2-7) then port 2 (frames 8-13), holds every bit on frame 14 and releases on frame
# 15; frames 16-30 are released. Every line is the runner's full 35-byte form; a shorter line exits
# 2. Written with Unix line ends on every host.
set(sc3000_ppi_body "")
set(sc3000_ppi_p1 01 02 04 08 10 20)
set(sc3000_ppi_p2 01 02 04 08 10 20)
foreach(frame RANGE 1 30)
  set(p1 00)
  set(p2 00)
  if(frame GREATER 1 AND frame LESS 8)
    math(EXPR index "${frame} - 2")
    list(GET sc3000_ppi_p1 ${index} p1)
  elseif(frame GREATER 7 AND frame LESS 14)
    math(EXPR index "${frame} - 8")
    list(GET sc3000_ppi_p2 ${index} p2)
  elseif(frame EQUAL 14)
    set(p1 3F)
    set(p2 3F)
  endif()
  string(APPEND sc3000_ppi_body "p1=${p1} p2=${p2} pause=0 reset=0 start=0\n")
endforeach()
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/sc3000_ppi.input
  CONTENT "${sc3000_ppi_body}" NEWLINE_STYLE UNIX @ONLY)

# Fault prevented: an SC-3000 whose $DC-$DF answers open bus or the SG-1000 pad bytes, a boot row
# that is not 7 so the pads are unreadable before a $DE write, a port A/B mapping that drops or
# swaps a pad bit, or a write that latches state. The walking-one sweep, the all-pressed and
# released steps, the boot-row read and the port C/control read are judged against the closed-form
# rows in tests/diag/expected.csv. The same bytes run as SG-1000 read the old $DC/$DD bytes and
# disagree, including $DE/$DF answering the port bytes.
# Timeout: 20 s floor; 2 x 0.05 s, two 30-frame runs, provisional.
cogmaster_add_test(NAME fixtures.sc3000_ppi.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sc3000_ppi -DMACHINE=sc3000
    -DPROFILE=sc3000 -DFRAMES=30 -DWANT_RECORDS=16
    -DINPUT=${PROJECT_BINARY_DIR}/tests/sc3000_ppi.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sc3000_ppi.sg
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/sc3000_ppi.sc3000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
cogmaster_add_test(NAME fixtures.sc3000_ppi.control
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sc3000_ppi -DMACHINE=sg1000
    -DPROFILE=sg1000-control -DFRAMES=30 -DWANT_RECORDS=16
    -DINPUT=${PROJECT_BINARY_DIR}/tests/sc3000_ppi.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sc3000_ppi.sg
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/sc3000_ppi.sg1000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# The sc3000_keyboard fixture presses the 62 matrix cells one key per frame (frames 1-62), then the
# ghosting pattern (frame 63) and its one-key control (64); frames 11-16 and 35-40 hold RESET so the
# $0066 count is 1 at frame 12, 1 at 16 and 2 at 36. The pads are $21/$0C on frame 1 only. Frames
# 65-68 are spare for the shared mailbox CRC, which spends about three frames of the run.
# keyboard_keys_hex turns a set of matrix bits into the runner's 21-hex-digit keys= field.
function(keyboard_keys_hex bits out)
  set(w0 0)
  set(w1 0)
  set(w2 0)
  foreach(bit IN LISTS bits)
    if(bit LESS 32)
      math(EXPR w0 "${w0} | (1 << ${bit})")
    elseif(bit LESS 64)
      math(EXPR s "${bit} - 32")
      math(EXPR w1 "${w1} | (1 << ${s})")
    else()
      math(EXPR s "${bit} - 64")
      math(EXPR w2 "${w2} | (1 << ${s})")
    endif()
  endforeach()
  set(digits "0123456789ABCDEF")
  set(hex "")
  foreach(shift IN ITEMS 16 12 8 4 0)
    math(EXPR nib "(${w2} >> ${shift}) & 0xF")
    string(SUBSTRING "${digits}" ${nib} 1 ch)
    string(APPEND hex "${ch}")
  endforeach()
  foreach(word IN ITEMS ${w1} ${w0})
    foreach(shift IN ITEMS 28 24 20 16 12 8 4 0)
      math(EXPR nib "(${word} >> ${shift}) & 0xF")
      string(SUBSTRING "${digits}" ${nib} 1 ch)
      string(APPEND hex "${ch}")
    endforeach()
  endforeach()
  set(${out} "${hex}" PARENT_SCOPE)
endfunction()

# The 62 cells in the order the fixture presses them (rows 0-3 columns 0-8, row 4 columns 0-3 and
# 5-8, row 5 columns 0-3, 5, 6, 8 and 11, row 6 columns 0-3, 5, 6, 8, 9, 10 and 11).
set(keyboard_cell_bits "")
foreach(r RANGE 0 3)
  foreach(c RANGE 0 8)
    math(EXPR b "${r} * 12 + ${c}")
    list(APPEND keyboard_cell_bits ${b})
  endforeach()
endforeach()
foreach(c IN ITEMS 0 1 2 3 5 6 7 8)
  math(EXPR b "4 * 12 + ${c}")
  list(APPEND keyboard_cell_bits ${b})
endforeach()
foreach(c IN ITEMS 0 1 2 3 5 6 8 11)
  math(EXPR b "5 * 12 + ${c}")
  list(APPEND keyboard_cell_bits ${b})
endforeach()
foreach(c IN ITEMS 0 1 2 3 5 6 8 9 10 11)
  math(EXPR b "6 * 12 + ${c}")
  list(APPEND keyboard_cell_bits ${b})
endforeach()
list(LENGTH keyboard_cell_bits keyboard_cell_count)
if(NOT keyboard_cell_count EQUAL 62)
  message(FATAL_ERROR "sc3000_keyboard: ${keyboard_cell_count} cells, expected 62")
endif()

# PERTURB holds cell 5 instead of cell 4 on frame 5, so the scan records a different observation
# and the judge must fail with "outside its row".
function(keyboard_script out perturb)
  set(body "")
  foreach(frame RANGE 1 68)
    set(p1 00)
    set(p2 00)
    set(reset 0)
    if(frame EQUAL 1)
      set(p1 21)
      set(p2 0C)
    endif()
    if((frame GREATER 10 AND frame LESS 17) OR (frame GREATER 34 AND frame LESS 41))
      set(reset 1)
    endif()
    set(bits "")
    if(frame LESS 63)
      math(EXPR idx "${frame} - 1")
      if(perturb AND frame EQUAL 5)
        math(EXPR idx "${idx} + 1")
      endif()
      list(GET keyboard_cell_bits ${idx} bit)
      list(APPEND bits ${bit})
    elseif(frame EQUAL 63)
      list(APPEND bits 0 12 1)
    elseif(frame EQUAL 64)
      list(APPEND bits 12)
    endif()
    keyboard_keys_hex("${bits}" keys)
    string(APPEND body "p1=${p1} p2=${p2} pause=0 reset=${reset} start=0 keys=${keys}\n")
  endforeach()
  set(${out} "${body}" PARENT_SCOPE)
endfunction()
keyboard_script(keyboard_body FALSE)
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/sc3000_keyboard.input
  CONTENT "${keyboard_body}" NEWLINE_STYLE UNIX @ONLY)

# Fault prevented: an SC-3000 keyboard scan that answers the wrong cell, a minus key that is not row
# 3 column 8, a row 7 that leaks a matrix key into the pads, a PPI readback that is not nibble-wise,
# a ghosted cell that does not read low, or a RESET that resets the CPU or the PPI. Every record is
# judged against the closed-form rows in tests/diag/expected.csv. The same bytes run as SG-1000 read
# the old $DC/$DD pad bytes and disagree throughout.
# Timeout: 30 s floor; 2 x 0.05 s, two 68-frame runs, provisional.
cogmaster_add_test(NAME fixtures.sc3000_keyboard.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sc3000_keyboard -DMACHINE=sc3000
    -DPROFILE=sc3000 -DFRAMES=68 -DWANT_RECORDS=44
    -DINPUT=${PROJECT_BINARY_DIR}/tests/sc3000_keyboard.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.sg
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/sc3000_keyboard.sc3000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 30)
cogmaster_add_test(NAME fixtures.sc3000_keyboard.control
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sc3000_keyboard -DMACHINE=sg1000
    -DPROFILE=sg1000-control -DFRAMES=68 -DWANT_RECORDS=44
    -DINPUT=${PROJECT_BINARY_DIR}/tests/sc3000_keyboard.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.sg
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/sc3000_keyboard.sg1000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 30)
# Fault prevented: the image's mailbox disagreeing with the independent model when both run the same
# script, so the two expressions of the protocol cannot both be wrong in the same way.
cogmaster_add_test(NAME fixtures.sc3000_keyboard.compare
  COMMAND cogmaster-test-keyboard-fixture ${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.sg - - compare
    ${PROJECT_BINARY_DIR}/tests/sc3000_keyboard.input
  LABELS fixtures portable TIMEOUT 10)
# Fault prevented: a judge that accepts a mailbox whose cell observations do not match the CSV. The
# script's frame 5 holds a different cell, so the scan records a different observation and the judge
# must fail with "outside its row".
keyboard_script(keyboard_body_bad TRUE)
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/sc3000_keyboard.bad.input
  CONTENT "${keyboard_body_bad}" NEWLINE_STYLE UNIX @ONLY)
# The command is built out here rather than from fixtures_mailbox: it is run one
# level deeper, inside expect_fail.cmake, so the emulator list must be the
# '|'-joined fixtures_inner_emulator. The outer form carries a $<SEMICOLON>,
# which a second list expansion splits into separate arguments and leaves a
# cross lane with no preopened directory, so the runner cannot read the image.
set(keyboard_bad_cmd ${CMAKE_COMMAND} -DCASE=mailbox
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DNAME=sc3000_keyboard
  -DMACHINE=sc3000 -DPROFILE=sc3000 -DFRAMES=68 -DWANT_RECORDS=44
  -DINPUT=${PROJECT_BINARY_DIR}/tests/sc3000_keyboard.bad.input
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.sg
  -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
  -DOUT=${fixtures_out}/sc3000_keyboard.bad.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" keyboard_bad_cmd "${keyboard_bad_cmd}")
cogmaster_add_test(NAME fixtures.sc3000_keyboard.control.cell
  COMMAND ${CMAKE_COMMAND} "-DCMD=${keyboard_bad_cmd}" -DCODE=1
    "-DREGEX=outside its row" -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 30)

# Fault prevented: the SG-1000 status image assembled to different bytes than the ones pinned (another
# assembler, a changed source, CRLF line endings), so the mailbox proof would judge a different program
# than the one pinned.
cogmaster_add_test(NAME fixtures.status_bits.image
  COMMAND ${CMAKE_COMMAND} -DCASE=pin -DNAME=status_bits
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/status_bits.sg
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
# Fault prevented: the SG-1000 status register's two open cases measured by the guest but never judged:
# bits 4-0 report the last sprite attribute entry the scan visited instead of a constant, and the fifth
# flag is gated while the frame flag is set. The fixture polls at known scan positions and every record
# is judged against its row in tests/diag/expected.csv, which the closed-form oracle derives.
# Timeout: 10 s floor; provisional until the first hosted run.
cogmaster_add_test(NAME fixtures.status_bits.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=status_bits -DMACHINE=sg1000
    -DVIDEO=sms -DREGION=ntsc-u -DPROFILE=sg
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/status_bits.sg -DFRAMES=30
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/status_bits.sg.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: an expectation fitted to a run instead of the model. The oracle recomputes all five
# status_bits rows from the documented model and the sprite lists before the mailbox judge runs.
cogmaster_add_test(NAME fixtures.status_bits.oracle
  COMMAND ${CMAKE_COMMAND} -DCASE=status_closed_form
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
# Fault prevented: a judge that accepts the old constant or the ungated fifth bit. Two CSV copies in
# the build tree change one row each: record 01 expects the constant $9F, and record 03 expects the
# ungated $C4. The fixture reports $83 and $85, so each judge must exit 1 with "outside its row".
set_property(DIRECTORY ${PROJECT_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv)
file(READ ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv status_csv)
string(REGEX REPLACE "(\nstatus_bits,01:[^,]*,[^,]*,)0083," "\\1009F," status_constant "${status_csv}")
string(REGEX REPLACE "(\nstatus_bits,03:[^,]*,[^,]*,)0085," "\\100C4," status_forced "${status_csv}")
file(WRITE ${fixtures_out}/status_constant.csv "${status_constant}")
file(WRITE ${fixtures_out}/status_forced.csv "${status_forced}")
# The emulator is inserted quoted at each command, not carried inside a shared list: expanding a list
# variable here unquoted resolves the escaped semicolons that keep qemu's "-L <sysroot>" inside one
# argument of the inner command, so on the be32 lane qemu cannot find the loader and the control fails
# for a reason unrelated to the judge.
set(status_mailbox -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run>
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=sg)
foreach(control IN ITEMS constant forced)
  set(cmd ${CMAKE_COMMAND} ${status_mailbox} "-DEMULATOR=${fixtures_inner_emulator}"
    -DNAME=status_bits -DMACHINE=sg1000
    -DVIDEO=sms -DREGION=ntsc-u -DPROFILE=sg
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/status_bits.sg -DFRAMES=30
    -DCSV=${fixtures_out}/status_${control}.csv
    -DOUT=${fixtures_out}/status_bits.${control}.txt -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME fixtures.status_bits.judge.${control}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# Fault prevented: V counter records that are measured but never judged, an expectation table with a
# transcription error that passes because the same error is in the fixture, and a PAL image that
# passes on an NTSC run. The first model has no 224 or 240 height, so its two runs use the 224 image
# and the rows of 192 lines.
# Timeout: 20 s floor; 2 x 1.50 s (macos-x64 lane for closed_form), slowest of 4 runs, run 43111533403.
foreach(tv IN ITEMS ntsc pal)
  set(region ntsc-u)
  set(heights 192 224)
  if(tv STREQUAL "pal")
    set(region pal)
    set(heights 192 224 240)
  endif()
  foreach(height IN LISTS heights)
    cogmaster_add_test(NAME fixtures.vdp_vtable.mailbox.${tv}.${height}
      COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=vdp_vtable_${height}
        -DREGION=${region} -DPROFILE=${tv}
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_vtable_${height}.sms -DFRAMES=30
        -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
        -DOUT=${fixtures_out}/vdp_vtable.${tv}.${height}.txt -P ${CMAKE_CURRENT_LIST_FILE}
      LABELS fixtures portable TIMEOUT 20)
  endforeach()
  cogmaster_add_test(NAME fixtures.vdp_vtable.sms1.${tv}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=vdp_vtable_224 -DMACHINE=sms1
      -DREGION=${region} -DPROFILE=${tv}-sms1
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_vtable_224.sms -DFRAMES=30
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/vdp_vtable.sms1.${tv}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 20)
endforeach()
cogmaster_add_test(NAME fixtures.vdp_vtable.closed_form
  COMMAND ${CMAKE_COMMAND} -DCASE=vtable_closed_form -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a Pause NMI on the wrong line or tick that no in-process test sees from a program,
# and a band fitted to a run. Each image counts n between the frame interrupt and the NMI, reads V
# in the handler and counts NMIs for a script that holds Pause for several frames and presses it
# again later; the n band comes from the listing's cycle counts (closed_form), not from a run. The
# Game Gear in its own mode has no Pause NMI, so its four records are 0. PAL placement is derived,
# not measured: no logic-analyser capture of a PAL console exists.
# Timeout: 20 s floor; 2 x 0.69 s (be32 lane for pal.240), slowest of 4 runs, run 43115877197.
foreach(tv IN ITEMS ntsc pal)
  set(region ntsc-u)
  set(heights 192 224)
  if(tv STREQUAL "pal")
    set(region pal)
    set(heights 192 224 240)
  endif()
  foreach(height IN LISTS heights)
    cogmaster_add_test(NAME fixtures.pause_nmi.mailbox.${tv}.${height}
      COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=pause_nmi_${height}
        -DREGION=${region} -DPROFILE=${tv} -DINPUT=${pause_input}
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/pause_nmi_${height}.sms -DFRAMES=40
        -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
        -DOUT=${fixtures_out}/pause_nmi.${tv}.${height}.txt -P ${CMAKE_CURRENT_LIST_FILE}
      LABELS fixtures portable TIMEOUT 20)
  endforeach()
endforeach()
cogmaster_add_test(NAME fixtures.pause_nmi.gg
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=pause_nmi_192 -DMACHINE=gg -DVIDEO=gg
    -DPROFILE=gg -DINPUT=${pause_input}
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/pause_nmi_192.sms -DFRAMES=40
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/pause_nmi.gg.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
cogmaster_add_test(NAME fixtures.pause_nmi.closed_form
  COMMAND ${CMAKE_COMMAND} -DCASE=pause_closed_form -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a VDP timing row fitted to a run. The sixteen rows are recomputed from the
# documented event ticks and the listing's cycle counts; the invalid rows are skipped, and a
# valid literal moved by one fails.
cogmaster_add_test(NAME fixtures.vdp_timing.closed_form
  COMMAND ${CMAKE_COMMAND} -DCASE=vdp_timing_closed_form
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a hand-off that looks complete from the state but never delivers the frame interrupt,
# and an expectation fitted to a run. The image sets no IM and no VDP register; EI/HALT must wake because
# the hand-off supplies R1 $A0 and IM 1. At the phase base it never wakes and the judge reports (hang).
# Timeout: 20 s floor; 2 x 0.02 s, one short run, provisional.
cogmaster_add_test(NAME fixtures.handoff_irq.mailbox.ntsc
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=handoff_irq
    -DREGION=ntsc-u -DPROFILE=ntsc
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/handoff_irq.sms -DFRAMES=40
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/handoff_irq.ntsc.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a Spider-Man closure resting on prose rather than a control, and an expectation fitted to a
# run. The image waits with EI/HALT and writes no VDP register, so the hand-off's R1 $A0 and IM 1 must reach the
# $0038 vector: irq_seen=1 is a derived row, judged green for the ntsc row that stayed fail.
# Timeout: 20 s floor; 2 x 0.02 s, one short run, provisional.
cogmaster_add_test(NAME fixtures.spiderman_shape.mailbox.ntsc
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=spiderman_shape
    -DREGION=ntsc-u -DPROFILE=ntsc
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/spiderman_shape.sms -DFRAMES=40
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/spiderman_shape.ntsc.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# The ports fixture once per profile: the I/O chip and the VDP answer by
# machine, region and TV standard. The Game Gear runs ports_gg, the same
# source under a Game Gear header, judged against the ports rows.
foreach(profile IN ITEMS sms-export sms-japan sms-pal gg)
  set(name ports)
  if(profile STREQUAL "sms-export")
    set(args -DMACHINE=sms -DREGION=ntsc-u)
  elseif(profile STREQUAL "sms-japan")
    set(args -DMACHINE=sms -DREGION=ntsc-j)
  elseif(profile STREQUAL "sms-pal")
    set(args -DMACHINE=sms -DREGION=pal)
  else()
    set(name ports_gg)
    set(args -DMACHINE=gg -DROM=ports)
  endif()
  # Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
  cogmaster_add_test(NAME fixtures.ports.${profile}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=${name} ${args} -DPROFILE=${profile}
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/${name}.sms -DFRAMES=120
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/ports.${profile}.txt
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# The sports_pad fixture polls once a frame. This list is its oracle: one entry per frame with the
# motion of port 1 (x, y) and the held pad byte. The scripts are written from it, and the values the
# rows of tests/diag/expected.csv must hold are computed from it below, so the two cannot drift. The
# pad sends the negated motion, at most 127 counts a read, and keeps the rest for the next read
# (SMS-CARTRIDGES section 3.5). Frames 11 and 12 are the idle-timeout probes and 13 to 15 hold buttons.
set(sports_frames 5,-3,00 0,0,00 127,-128,00 300,-300,00 0,0,00 0,0,00 -200,50,00 0,0,00 1,1,00 -1,-1,00
  5,-100,00 5,-100,00 0,0,10 0,0,20 0,0,30 9,-4,00 9,-4,00 7,3,00)
list(LENGTH sports_frames sports_count)

function(sports_axis out value)
  set(sign +)
  if(value LESS 0)
    set(sign -)
    math(EXPR value "-(${value})")
  endif()
  string(LENGTH "${value}" digits)
  math(EXPR pad "5 - ${digits}")
  string(REPEAT 0 ${pad} zeros)
  set(${out} "${sign}${zeros}${value}" PARENT_SCOPE)
endfunction()

# Writes the runner script for the list FRAMES names: MOTION 0 gives the same buttons with no motion, DROP the
# 1-based frame whose x motion is left out.
function(device_script path motion drop frames)
  set(body "")
  set(frame 0)
  foreach(entry IN LISTS ${frames})
    math(EXPR frame "${frame} + 1")
    string(REPLACE "," ";" entry "${entry}")
    list(GET entry 0 x)
    list(GET entry 1 y)
    list(GET entry 2 held)
    if(NOT motion)
      set(x 0)
      set(y 0)
    elseif(frame EQUAL drop)
      set(x 0)
    endif()
    sports_axis(xs ${x})
    sports_axis(ys ${y})
    string(APPEND body "p1=${held} p2=00 pause=0 reset=0 start=0 x1=${xs} y1=${ys} x2=+00000 y2=+00000\n")
  endforeach()
  file(WRITE ${path} "${body}")
endfunction()
device_script(${PROJECT_BINARY_DIR}/tests/sports.input 1 0 sports_frames)
device_script(${PROJECT_BINARY_DIR}/tests/sports-dropped.input 1 1 sports_frames)
device_script(${PROJECT_BINARY_DIR}/tests/sports-still.input 0 0 sports_frames)

# One read of the pad: the byte of an axis is the negated motion clamped to 127, the rest stays.
macro(sports_latch axis)
  set(step ${sports_acc_${axis}})
  if(step GREATER 127)
    set(step 127)
  elseif(step LESS -127)
    set(step -127)
  endif()
  math(EXPR sports_acc_${axis} "${sports_acc_${axis}} - (${step})")
  math(EXPR sports_byte_${axis} "(-(${step})) & 255")
endmacro()

set(sports_acc_x 0)
set(sports_acc_y 0)
set(sports_want "")
set(frame 0)
foreach(entry IN LISTS sports_frames)
  math(EXPR frame "${frame} + 1")
  string(REPLACE "," ";" entry "${entry}")
  list(GET entry 0 x)
  list(GET entry 1 y)
  list(GET entry 2 held)
  math(EXPR sports_acc_x "${sports_acc_x} + ${x}")
  math(EXPR sports_acc_y "${sports_acc_y} + ${y}")
  sports_latch(x)
  sports_latch(y)
  if(frame LESS 11)
    math(EXPR value "(${sports_byte_y} << 8) | ${sports_byte_x}")
  elseif(frame EQUAL 11)
    # The second fall after 511 cycles goes on with Y: the high nibble of Y's byte.
    math(EXPR value "(${sports_byte_x} >> 4) | ((${sports_byte_y} >> 4) << 8)")
  elseif(frame EQUAL 12)
    # After 512 cycles it starts again, with the motion that is left.
    math(EXPR first "${sports_byte_x} >> 4")
    sports_latch(x)
    math(EXPR value "${first} | ((${sports_byte_x} >> 4) << 8)")
  elseif(frame LESS 16)
    math(EXPR value "((0x${held} >> 4) & 3) * 257")
  else()
    continue()
  endif()
  list(APPEND sports_want ${value})
endforeach()
set_property(DIRECTORY ${PROJECT_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv)
file(STRINGS ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv sports_rows REGEX "^sports_pad,")
list(LENGTH sports_rows sports_row_count)
if(NOT sports_row_count EQUAL 30)
  message(FATAL_ERROR "tests/diag/expected.csv: ${sports_row_count} sports_pad rows, expected 30")
endif()
foreach(row IN LISTS sports_rows)
  string(REPLACE "," ";" row "${row}")
  list(GET row 1 test)
  list(GET row 3 literal)
  string(SUBSTRING "${test}" 0 2 id)
  math(EXPR index "0x${id} - 1")
  math(EXPR literal "0x${literal}")
  list(GET sports_want ${index} want)
  if(NOT literal EQUAL want)
    message(FATAL_ERROR "tests/diag/expected.csv: sports_pad row ${test} is ${literal}, the delta list gives ${want}")
  endif()
endforeach()

# Fault prevented: a Sports Pad read sequence that drops, doubles or flips a delta, or a profile on which the
# sequence differs, so a game tracks the wrong way or desyncs. The same rows are judged on the export and the
# Japanese console; a script missing one delta and a plain pad on the port must each fall outside a row.
# Timeout: 10 s floor; 2 x 0.27 s, slowest of 1 run, run 42973268415.
foreach(profile IN ITEMS export japan)
  set(region ntsc-u)
  if(profile STREQUAL "japan")
    set(region ntsc-j)
  endif()
  cogmaster_add_test(NAME fixtures.sports_pad.mailbox.${profile}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sports_pad -DMACHINE=sms -DREGION=${region}
      -DPROFILE=sms-${profile} -DPORT1=sports -DINPUT=${PROJECT_BINARY_DIR}/tests/sports.input
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/sports_pad.sms -DFRAMES=${sports_count}
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/sports_pad.${profile}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
foreach(control IN ITEMS dropped_delta pad)
  set(input sports-dropped)
  set(device sports)
  if(control STREQUAL "pad")
    set(input sports-still)
    set(device pad)
  endif()
  set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
    -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=sms-export -DNAME=sports_pad
    -DMACHINE=sms -DREGION=ntsc-u -DPORT1=${device} -DINPUT=${PROJECT_BINARY_DIR}/tests/${input}.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sports_pad.sms -DFRAMES=${sports_count}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/sports_pad.${control}.txt
    -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME fixtures.sports_pad.control.${control}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# Fault prevented: a table default that never reaches a host, or a Paddle dump that loads as export and plays as a pad.
# The Sports Pad image, run with no --port1, --machine or --region, takes its controller from the table and is judged
# against the same rows as the explicit export case.
# Timeout: 10 s floor; 2 x 0.24 s, slowest of 1 run, run 42978311844.
cogmaster_add_test(NAME fixtures.sports_pad.default
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=sports_pad -DPROFILE=sms-export
    -DINPUT=${PROJECT_BINARY_DIR}/tests/sports.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/sports_pad.sms -DFRAMES=${sports_count}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/sports_pad.default.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a recorded delta script that replays to a different frame, so a replay no longer matches the
# run it recorded. The library records the pad's motion on every TV standard, the runner replays the written
# script to the same hash, and the same script with one count changed in its last record must not.
# Timeout: 10 s floor; 2 x 3.67 s, slowest of 1 run, run 42973268415.
set(sports_replay -DCASE=replay -DNAME=sports_pad -DIMAGE=${COGMASTER_FIXTURES_DIR}/sports_pad.sms
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DRECORDER=$<TARGET_FILE:cogmaster-test-ports-devices>
  -DRUN=$<TARGET_FILE:cogmaster-run> -DDEVICE=sports -DREGIONS=ntsc-u,ntsc-j,pal -DFRAMES=40)
cogmaster_add_test(NAME fixtures.sports_pad.replay
  COMMAND ${CMAKE_COMMAND} ${sports_replay} "-DEMULATOR=${fixtures_emulator}"
    -DSCRIPT=${fixtures_out}/sports_pad.replay.input -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
set(cmd ${CMAKE_COMMAND} ${sports_replay} "-DEMULATOR=${fixtures_inner_emulator}" -DEDIT=1
  -DSCRIPT=${fixtures_out}/sports_pad.replay_control.input -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.sports_pad.replay_control
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=differs[^a-zA-Z]+from[^a-zA-Z]+the[^a-zA-Z]+recording"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# The paddle fixture reads the position once a frame for the first 14 frames and then runs its sweep, which
# takes a few more, so the script's tail is motionless. This list is its oracle: x, y and the held pad byte of
# port 1 a frame (a Paddle ignores y, and frames 2 and 8 send one; bit 4 of the byte is its button). The scripts
# are written from it and the position of each frame is computed from it below: the position starts at 128 and
# is clamped to 0 to 255 after every frame's motion, the way a pot stops at its ends (SMS-CARTRIDGES section 3.6).
set(paddle_deltas 5,0,00 -3,9,00 100,0,00 100,0,10 -2,0,00 0,0,00 -300,0,00 4,-6,00 -9,0,00 1,0,00 120,0,10
  0,0,00 -121,0,00 127,0,00)
set(paddle_frames ${paddle_deltas} 0,0,00 0,0,00 0,0,00 0,0,00 0,0,00 0,0,00 0,0,00 0,0,00 0,0,00 0,0,00 0,0,00
  0,0,00)
list(LENGTH paddle_frames paddle_count)
device_script(${PROJECT_BINARY_DIR}/tests/paddle.input 1 0 paddle_frames)
device_script(${PROJECT_BINARY_DIR}/tests/paddle-dropped.input 1 1 paddle_frames)
device_script(${PROJECT_BINARY_DIR}/tests/paddle-still.input 0 0 paddle_frames)

set(paddle_at 128)
set(paddle_want "")
foreach(entry IN LISTS paddle_deltas)
  string(REPLACE "," ";" entry "${entry}")
  list(GET entry 0 x)
  list(GET entry 2 held)
  math(EXPR paddle_at "${paddle_at} + ${x}")
  if(paddle_at LESS 0)
    set(paddle_at 0)
  elseif(paddle_at GREATER 255)
    set(paddle_at 255)
  endif()
  math(EXPR value "${paddle_at} + (((0x${held} >> 4) & 1) << 8)")
  list(APPEND paddle_want ${value})
endforeach()
file(STRINGS ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv paddle_rows REGEX "^paddle,")
list(LENGTH paddle_rows paddle_row_count)
if(NOT paddle_row_count EQUAL 26)
  message(FATAL_ERROR "tests/diag/expected.csv: ${paddle_row_count} paddle rows, expected 26")
endif()
foreach(row IN LISTS paddle_rows)
  string(REPLACE "," ";" row "${row}")
  list(GET row 1 test)
  list(GET row 3 literal)
  string(SUBSTRING "${test}" 0 2 id)
  math(EXPR index "0x${id} - 0x0C")
  if(index LESS 0)
    continue()
  endif()
  math(EXPR literal "0x${literal}")
  list(GET paddle_want ${index} want)
  if(NOT literal EQUAL want)
    message(FATAL_ERROR "tests/diag/expected.csv: paddle row ${test} is ${literal}, the delta list gives ${want}")
  endif()
endforeach()

# Fault prevented: a Paddle TR clock that locks to a game's polling loop (a frozen reading of 0 or 100 percent) or a
# position that drifts from the scripted deltas, so a Japanese paddle title cannot be played. The Japanese console
# judges every record; the export console, given a plain pad, judges the region test alone. A frozen TR, a plain pad
# and a script missing one delta must each fall outside a row.
# Timeout: 10 s floor; 2 x 0.33 s, slowest of 1 run, run 42973268415.
foreach(profile IN ITEMS japan export)
  set(region ntsc-j)
  set(device paddle)
  set(input paddle)
  if(profile STREQUAL "export")
    set(region ntsc-u)
    set(device pad)
    set(input paddle-still)
  endif()
  cogmaster_add_test(NAME fixtures.paddle.mailbox.${profile}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=paddle -DMACHINE=sms -DREGION=${region}
      -DPROFILE=sms-${profile} -DPORT1=${device} -DINPUT=${PROJECT_BINARY_DIR}/tests/${input}.input
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/paddle.sms -DFRAMES=${paddle_count}
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/paddle.${profile}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
foreach(control IN ITEMS frozen pad dropped_delta)
  set(device paddle)
  set(input paddle-dropped)
  if(NOT control STREQUAL "dropped_delta")
    set(device none)
    set(input paddle-still)
    if(control STREQUAL "pad")
      set(device pad)
    endif()
  endif()
  set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
    -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=sms-japan -DNAME=paddle
    -DMACHINE=sms -DREGION=ntsc-j -DPORT1=${device} -DINPUT=${PROJECT_BINARY_DIR}/tests/${input}.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/paddle.sms -DFRAMES=${paddle_count}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/paddle.${control}.txt
    -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME fixtures.paddle.control.${control}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# The same fault for the Paddle image, whose table row also gives its region: run with no --port1 and no --region it
# is a Japanese-console dump with a Paddle and is judged on the Japanese rows. The control names an export region, so
# the default degrades to a pad and the detect rows must fail.
# Timeout: 10 s floor; 2 x 0.32 s, slowest of 1 run, run 42978311844.
cogmaster_add_test(NAME fixtures.paddle.default
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=paddle -DPROFILE=sms-japan
    -DINPUT=${PROJECT_BINARY_DIR}/tests/paddle.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/paddle.sms -DFRAMES=${paddle_count}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/paddle.default.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=sms-japan -DNAME=paddle
  -DREGION=ntsc-u -DINPUT=${PROJECT_BINARY_DIR}/tests/paddle-still.input
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/paddle.sms -DFRAMES=${paddle_count}
  -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/paddle.degrade.txt
  -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.paddle.control.degrade
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a Paddle position accumulated in state that a replay of the recorded deltas does not
# reproduce. The same replay case, on the Japanese console the Paddle needs: the recorder drives the paddle image,
# the runner replays the script it wrote to the same hash, and one count changed in the last record must not.
# Timeout: 10 s floor; 2 x 1.31 s, slowest of 1 run, run 42973268415.
set(paddle_replay -DCASE=replay -DNAME=paddle -DIMAGE=${COGMASTER_FIXTURES_DIR}/paddle.sms
  -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt -DRECORDER=$<TARGET_FILE:cogmaster-test-ports-devices>
  -DRUN=$<TARGET_FILE:cogmaster-run> -DDEVICE=paddle -DREGIONS=ntsc-j -DFRAMES=40)
cogmaster_add_test(NAME fixtures.paddle.replay
  COMMAND ${CMAKE_COMMAND} ${paddle_replay} "-DEMULATOR=${fixtures_emulator}"
    -DSCRIPT=${fixtures_out}/paddle.replay.input -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
set(cmd ${CMAKE_COMMAND} ${paddle_replay} "-DEMULATOR=${fixtures_inner_emulator}" -DEDIT=1
  -DSCRIPT=${fixtures_out}/paddle.replay_control.input -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.paddle.replay_control
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=differs[^a-zA-Z]+from[^a-zA-Z]+the[^a-zA-Z]+recording"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# The glasses fixture writes the shutter register from the table in tests/roms/src/glasses.asm: one entry a
# frame, 0 or 1 the byte written and 255 (the $FF in the source) no write. The table is the oracle; the counts
# the runner must print are computed from it here, so neither can drift. A write lands in its own frame, the
# eye in force carries into a frame with no write, and a frame before the first write reports none (SMS-
# CARTRIDGES-AND-PERIPHERALS section 3.4); flips counts the frames whose eye differs from the last one shown.
# The run is the table's 24 frames plus the six the mailbox work takes.
set(glasses_table 255 255 0 1 0 1 0 1 0 1 0 255 255 255 255 255 0 1 0 1 0 1 0 1)
set(glasses_count 30)
file(STRINGS ${fixtures_src}/glasses.asm glasses_rows REGEX "^[ \t]+[.]DB[ \t]")
list(LENGTH glasses_rows glasses_row_count)
if(NOT glasses_row_count EQUAL 1)
  message(FATAL_ERROR "tests/roms/src/glasses.asm: ${glasses_row_count} .DB rows, expected the one table")
endif()
string(REGEX REPLACE "^[ \t]+[.]DB[ \t]+" "" glasses_row "${glasses_rows}")
string(REGEX REPLACE "[ \t]" "" glasses_row "${glasses_row}")
string(REPLACE "$" "0x" glasses_row "${glasses_row}")
string(REPLACE "," ";" glasses_row "${glasses_row}")
set(glasses_source "")
foreach(entry IN LISTS glasses_row)
  math(EXPR entry "${entry}")
  list(APPEND glasses_source ${entry})
endforeach()
if(NOT glasses_source STREQUAL glasses_table)
  message(FATAL_ERROR "tests/roms/src/glasses.asm: the table is ${glasses_source}, tests.cmake holds ${glasses_table}")
endif()
set(glasses_seen none)
set(glasses_last none)
set(glasses_want_none 0)
set(glasses_want_left 0)
set(glasses_want_right 0)
set(glasses_want_flips 0)
foreach(frame RANGE 1 ${glasses_count})
  set(entry 255)
  list(LENGTH glasses_table glasses_length)
  if(frame LESS_EQUAL glasses_length)
    math(EXPR index "${frame} - 1")
    list(GET glasses_table ${index} entry)
  endif()
  if(NOT entry EQUAL 255)
    set(glasses_seen right)
    math(EXPR left "${entry} & 1")
    if(left)
      set(glasses_seen left)
    endif()
  endif()
  math(EXPR glasses_want_${glasses_seen} "${glasses_want_${glasses_seen}} + 1")
  if(NOT glasses_seen STREQUAL "none")
    if(NOT glasses_last STREQUAL "none" AND NOT glasses_last STREQUAL glasses_seen)
      math(EXPR glasses_want_flips "${glasses_want_flips} + 1")
    endif()
    set(glasses_last ${glasses_seen})
  endif()
endforeach()
# The cross-lane frame hash of the image runs as many frames as this neutral script has lines.
set(glasses_frames "")
foreach(frame RANGE 1 ${glasses_count})
  list(APPEND glasses_frames 0,0,00)
endforeach()
device_script(${PROJECT_BINARY_DIR}/tests/glasses.input 0 0 glasses_frames)
# The cross-lane frame hash of the BIOS run is its last frame's: two frames end inside the owned image's BIOS phase,
# where the picture is not the blank frame a fast boot shows (from the third frame the probe cartridge has the
# machine and both boots hash alike, so a longer run would compare nothing the BIOS phase did).
set(bios_frames "")
foreach(frame RANGE 1 2)
  list(APPEND bios_frames 0,0,00)
endforeach()
device_script(${PROJECT_BINARY_DIR}/tests/bios.input 0 0 bios_frames)
set(fixtures_eyes -DCASE=eyes -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DNAME=glasses -DFRAMES=${glasses_count}
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/glasses.sms -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv)

# Fault prevented: a 3-D eye reported in the wrong frame, lost when the cartridge is disabled, invented on a
# Game Gear, or a frame hash that changes with the eye report. The export and Japanese consoles must print the
# table's counts (the cartridge-off frames and the one-write frames included), a Game Gear none for every frame,
# and a count off by one must fail.
# Timeout: 10 s floor; 2 x 0.73 s, slowest of 1 run, run 42973268415.
foreach(profile IN ITEMS export japan gg)
  set(args -DMACHINE=sms -DREGION=ntsc-u -DWANT_none=${glasses_want_none} -DWANT_left=${glasses_want_left}
    -DWANT_right=${glasses_want_right} -DWANT_flips=${glasses_want_flips} -DWANT_last=${glasses_last})
  if(profile STREQUAL "japan")
    set(args -DMACHINE=sms -DREGION=ntsc-j -DWANT_none=${glasses_want_none} -DWANT_left=${glasses_want_left}
      -DWANT_right=${glasses_want_right} -DWANT_flips=${glasses_want_flips} -DWANT_last=${glasses_last})
  elseif(profile STREQUAL "gg")
    set(args -DMACHINE=gg -DWANT_none=${glasses_count} -DWANT_left=0 -DWANT_right=0 -DWANT_flips=0 -DWANT_last=none)
  endif()
  cogmaster_add_test(NAME fixtures.glasses.eyes.${profile}
    COMMAND ${CMAKE_COMMAND} ${fixtures_eyes} ${args} -DPROFILE=${profile}
      -DOUT=${fixtures_out}/glasses.${profile}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
math(EXPR glasses_off "${glasses_want_left} + 1")
set(cmd ${CMAKE_COMMAND} ${fixtures_eyes} "-DEMULATOR=${fixtures_inner_emulator}" -DMACHINE=sms -DREGION=ntsc-u
  -DWANT_none=${glasses_want_none} -DWANT_left=${glasses_off} -DWANT_right=${glasses_want_right}
  -DWANT_flips=${glasses_want_flips} -DWANT_last=${glasses_last} -DPROFILE=export
  -DOUT=${fixtures_out}/glasses.control.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.glasses.eyes.control
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=eyes: left=${glasses_want_left}, expected ${glasses_off}"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)
cogmaster_add_test(NAME fixtures.glasses.hash_same
  COMMAND ${CMAKE_COMMAND} -DCASE=eyes_hash -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}" -DNAME=glasses
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/glasses.sms -DFRAMES=${glasses_count} -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)

# The light_phaser fixture's oracle. Every expected value is derived here from the positions the source defines
# and from the sensor's rule (a disc of radius 6 around the aim, the light ending at the first dot that is not
# bright, H = (dot + 35) >> 1 for a release at that dot, 38 ticks after it is drawn), never read from a run of
# the core; each literal in tests/diag/expected.csv must equal what this derives. A dot is 0-based here, and an
# aim in a script is the dot plus one.
file(STRINGS ${fixtures_src}/light_phaser.asm lp_defines
  REGEX "^[.]DEFINE (SQ_X|SQ_Y|DARK_X|DARK_Y|BAND_X|BAND_Y|PHASE_[A-Z]+) [0-9]+$")
foreach(lp_define IN LISTS lp_defines)
  string(REGEX REPLACE "^[.]DEFINE ([A-Z_]+) ([0-9]+)$" "\\1" lp_key "${lp_define}")
  string(REGEX REPLACE "^[.]DEFINE ([A-Z_]+) ([0-9]+)$" "\\2" lp_value "${lp_define}")
  set(lp_${lp_key} ${lp_value})
endforeach()
foreach(lp_key IN ITEMS SQ_X SQ_Y DARK_X DARK_Y BAND_X BAND_Y PHASE_PARKED PHASE_PERIODS PHASE_DARK PHASE_SQUARE
    PHASE_BAND)
  if(NOT DEFINED lp_${lp_key})
    message(FATAL_ERROR "tests/roms/src/light_phaser.asm: no .DEFINE ${lp_key}")
  endif()
endforeach()
set(lp_periods 29 31 47 64 97 100 101 200 114 228)
set(lp_total 40)

# The half width of the disc's chord dy rows from the aim: the largest h with h * h + dy * dy within 6 * 6.
function(lp_half out dy)
  math(EXPR dy "${dy} * ${dy}")
  set(h 6)
  while(h GREATER 0)
    math(EXPR size "${h} * ${h} + ${dy}")
    if(size LESS_EQUAL 36)
      break()
    endif()
    math(EXPR h "${h} - 1")
  endwhile()
  set(${out} ${h} PARENT_SCOPE)
endfunction()

# The dot the light ends at on ROW when the aim is dot AIM_X of row AIM_Y: the first dot after the chord's lit run
# that is not lit, the dot after the chord counting as dark; 0 when the row has no light. SHAPE is square (a lit
# 16 by 16 square at LEFT, TOP) or band (a lit line across the whole width on row TOP).
function(lp_release out shape left top aim_x aim_y row)
  math(EXPR dy "${row} - ${aim_y}")
  lp_half(h ${dy})
  math(EXPR first "${aim_x} - ${h}")
  if(first LESS 0)
    set(first 0)
  endif()
  math(EXPR last "${aim_x} + ${h}")
  if(last GREATER 255)
    set(last 255)
  endif()
  math(EXPR stop "${last} + 1")
  math(EXPR right "${left} + 15")
  math(EXPR bottom "${top} + 15")
  set(release 0)
  set(was 0)
  foreach(dot RANGE ${first} ${stop})
    set(lit 0)
    if(dot LESS_EQUAL last)
      if(shape STREQUAL "band" AND row EQUAL top)
        set(lit 1)
      elseif(shape STREQUAL "square" AND row GREATER_EQUAL top AND row LESS_EQUAL bottom
          AND dot GREATER_EQUAL left AND dot LESS_EQUAL right)
        set(lit 1)
      endif()
    endif()
    if(was AND NOT lit AND release EQUAL 0)
      set(release ${dot})
    endif()
    set(was ${lit})
  endforeach()
  set(${out} ${release} PARENT_SCOPE)
endfunction()

# The aim at the square's right edge dot and centre row dot. The light must end at the dot after the edge on
# every one of the 13 rows of the disc, so the latched H does not depend on the row; this is checked here.
math(EXPR lp_square_x "${lp_SQ_X} + 15")
math(EXPR lp_square_y "${lp_SQ_Y} + 8")
foreach(lp_dy RANGE -6 6)
  math(EXPR lp_row "${lp_square_y} + ${lp_dy}")
  lp_release(lp_release_dot square ${lp_SQ_X} ${lp_SQ_Y} ${lp_square_x} ${lp_square_y} ${lp_row})
  math(EXPR lp_want_dot "${lp_SQ_X} + 16")
  if(NOT lp_release_dot EQUAL lp_want_dot)
    message(FATAL_ERROR "tests/roms/src/light_phaser.asm: the light ends at dot ${lp_release_dot} on row ${lp_row}, "
      "expected ${lp_want_dot} on every row of the disc")
  endif()
endforeach()
math(EXPR lp_square_h "(${lp_SQ_X} + 16 + 35) >> 1")
# The line: the aim is on its dot row and the light ends at the end of the chord.
math(EXPR lp_band_x "${lp_BAND_X} - 1")
lp_release(lp_band_dot band 0 ${lp_BAND_Y} ${lp_band_x} ${lp_BAND_Y} ${lp_BAND_Y})
math(EXPR lp_want_dot "${lp_BAND_X} + 6")
if(NOT lp_band_dot EQUAL lp_want_dot)
  message(FATAL_ERROR "tests/roms/src/light_phaser.asm: the light ends at dot ${lp_band_dot} on the line, "
    "expected ${lp_want_dot}")
endif()
math(EXPR lp_band_h "(${lp_BAND_X} + 6 + 35) >> 1")

# Four hex digits, upper case.
function(lp_hex out value)
  math(EXPR value "${value}" OUTPUT_FORMAT HEXADECIMAL)
  string(REGEX REPLACE "^0x" "" value "${value}")
  string(TOUPPER "${value}" value)
  string(LENGTH "${value}" digits)
  math(EXPR pad "4 - ${digits}")
  string(REPEAT 0 ${pad} zeros)
  set(${out} "${zeros}${value}" PARENT_SCOPE)
endfunction()

# The rows the fixture must hold, as "<test>|<profile>|<expected>"; plus or minus 1 H count around a derived one.
set(lp_want_rows "01:parked_th_low_reads|*|0000" "16:dark_th_low_reads|*|0000" "17:lit_th_low_reads|*|0001-FFFF"
  "1A:th_bit_that_saw_light|port1|0040" "1A:th_bit_that_saw_light|port2|0080")
function(lp_range out value)
  math(EXPR low "${value} - 1")
  math(EXPR high "${value} + 1")
  lp_hex(low_hex ${low})
  lp_hex(high_hex ${high})
  set(${out} "${low_hex}-${high_hex}" PARENT_SCOPE)
endfunction()
lp_range(lp_square_range ${lp_square_h})
lp_range(lp_band_range ${lp_band_h})
set(lp_index 0)
foreach(lp_period IN LISTS lp_periods)
  math(EXPR lp_id_b "2 + ${lp_index}")
  math(EXPR lp_id_a "12 + ${lp_index}")
  lp_hex(lp_id_b ${lp_id_b})
  lp_hex(lp_id_a ${lp_id_a})
  string(SUBSTRING "${lp_id_b}" 2 2 lp_id_b)
  string(SUBSTRING "${lp_id_a}" 2 2 lp_id_a)
  string(LENGTH "${lp_period}" lp_digits)
  math(EXPR lp_pad "3 - ${lp_digits}")
  string(REPEAT 0 ${lp_pad} lp_zeros)
  list(APPEND lp_want_rows "${lp_id_b}:period_${lp_zeros}${lp_period}_after_th_high|*|${lp_square_range}"
    "${lp_id_a}:period_${lp_zeros}${lp_period}_after_poll|*|${lp_square_range}")
  math(EXPR lp_index "${lp_index} + 1")
endforeach()
# The V counter read at the poll: the disc's first row to its last, two rows either side for the loop and the
# read, and one more line per 228 cycles of loop (both periods here are shorter than a line).
math(EXPR lp_v_low "${lp_SQ_Y} + 2 - 2")
math(EXPR lp_v_high "${lp_SQ_Y} + 14 + 2 + 1")
lp_hex(lp_v_low_hex ${lp_v_low})
lp_hex(lp_v_high_hex ${lp_v_high})
list(APPEND lp_want_rows "18:period_029_v_counter|*|${lp_v_low_hex}-${lp_v_high_hex}"
  "19:period_064_v_counter|*|${lp_v_low_hex}-${lp_v_high_hex}"
  "1B:line_after_th_high|*|${lp_band_range}" "1C:line_after_poll|*|${lp_band_range}")
list(LENGTH lp_want_rows lp_want_count)
file(STRINGS ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv lp_rows REGEX "^light_phaser,")
list(LENGTH lp_rows lp_row_count)
if(NOT lp_row_count EQUAL lp_want_count)
  message(FATAL_ERROR "tests/diag/expected.csv: ${lp_row_count} light_phaser rows, the oracle derives ${lp_want_count}")
endif()
foreach(lp_row IN LISTS lp_rows)
  string(REPLACE "," ";" lp_row "${lp_row}")
  list(GET lp_row 1 lp_test)
  list(GET lp_row 2 lp_profile)
  list(GET lp_row 3 lp_literal)
  if(NOT "${lp_test}|${lp_profile}|${lp_literal}" IN_LIST lp_want_rows)
    message(FATAL_ERROR "tests/diag/expected.csv: light_phaser row ${lp_test} (${lp_profile}) is ${lp_literal}, "
      "which the oracle does not derive")
  endif()
endforeach()

# The scripts, one line a frame. The part of the program that runs in a frame is named by the source's PHASE_
# values: the ten periods and the lit run aim at the square, the dark part at the dark square's centre, the line
# part at the line, and every other frame has no aim. The trigger is never pulled. phaser aims port 1, port2
# aims port 2, left is the same 16 dots to the left, parked has no aim and dark aims at the dark square all the
# time (the runs that must equal a pad's).
math(EXPR lp_dark_x "${lp_DARK_X} + 9")
math(EXPR lp_dark_y "${lp_DARK_Y} + 9")
math(EXPR lp_square_aim_x "${lp_SQ_X} + 16")
math(EXPR lp_square_aim_y "${lp_SQ_Y} + 9")
math(EXPR lp_band_aim_y "${lp_BAND_Y} + 1")
math(EXPR lp_periods_end "${lp_PHASE_PERIODS} + 9")
set(lp_zero "+00000")
foreach(lp_variant IN ITEMS phaser port2 left parked dark)
  set(lp_body "")
  foreach(lp_frame RANGE 1 ${lp_total})
    set(lp_ax 0)
    set(lp_ay 0)
    if(lp_frame EQUAL lp_PHASE_SQUARE OR (lp_frame GREATER_EQUAL lp_PHASE_PERIODS AND lp_frame LESS_EQUAL lp_periods_end))
      set(lp_ax ${lp_square_aim_x})
      set(lp_ay ${lp_square_aim_y})
    elseif(lp_frame EQUAL lp_PHASE_DARK)
      set(lp_ax ${lp_dark_x})
      set(lp_ay ${lp_dark_y})
    elseif(lp_frame EQUAL lp_PHASE_BAND)
      set(lp_ax ${lp_BAND_X})
      set(lp_ay ${lp_band_aim_y})
    endif()
    if(lp_variant STREQUAL "left" AND lp_ax GREATER 0)
      math(EXPR lp_ax "${lp_ax} - 16")
    elseif(lp_variant STREQUAL "parked")
      set(lp_ax 0)
      set(lp_ay 0)
    elseif(lp_variant STREQUAL "dark")
      set(lp_ax ${lp_dark_x})
      set(lp_ay ${lp_dark_y})
    endif()
    sports_axis(lp_xs ${lp_ax})
    sports_axis(lp_ys ${lp_ay})
    if(lp_variant STREQUAL "port2")
      string(APPEND lp_body "p1=00 p2=00 pause=0 reset=0 start=0 x1=${lp_zero} y1=${lp_zero} x2=${lp_xs} y2=${lp_ys}\n")
    else()
      string(APPEND lp_body "p1=00 p2=00 pause=0 reset=0 start=0 x1=${lp_xs} y1=${lp_ys} x2=${lp_zero} y2=${lp_zero}\n")
    endif()
  endforeach()
  set(lp_file phaser-${lp_variant})
  if(lp_variant STREQUAL "phaser")
    set(lp_file phaser)
  endif()
  file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/${lp_file}.input CONTENT "${lp_body}" NEWLINE_STYLE UNIX @ONLY)
endforeach()

# Fault prevented: a sensor that latches at the read, at the leading edge or at the wrong delay, a geometric TH
# that a loop length locks away from, or a fixture whose aim is a pixel off. The same rows are judged on the
# export, Japanese, PAL and first-model consoles with the gun on port 1, and on port 2 with a pad on port 1 (the
# row that names the TH bit differs); an aim 16 dots to the left, no aim and a pad on the port must each fall
# outside a row.
# Timeout: 10 s floor; 2 x 0.41 s (mailbox.japan on be32), slowest of 1 run, run 43010180943.
foreach(profile IN ITEMS export japan pal sms1)
  set(machine sms)
  set(region ntsc-u)
  if(profile STREQUAL "japan")
    set(region ntsc-j)
  elseif(profile STREQUAL "pal")
    set(region pal)
  elseif(profile STREQUAL "sms1")
    set(machine sms1)
  endif()
  cogmaster_add_test(NAME fixtures.light_phaser.mailbox.${profile}
    COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=light_phaser -DMACHINE=${machine} -DREGION=${region}
      -DPROFILE=port1 -DPORT1=lphaser -DINPUT=${PROJECT_BINARY_DIR}/tests/phaser.input
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/light_phaser.sms -DFRAMES=${lp_total}
      -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      -DOUT=${fixtures_out}/light_phaser.${profile}.txt -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 10)
endforeach()
cogmaster_add_test(NAME fixtures.light_phaser.port2
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=light_phaser -DMACHINE=sms -DREGION=ntsc-u
    -DPROFILE=port2 -DPORT1=pad -DPORT2=lphaser -DINPUT=${PROJECT_BINARY_DIR}/tests/phaser-port2.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/light_phaser.sms -DFRAMES=${lp_total}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/light_phaser.port2.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 10)
# Timeout: 10 s floor; 2 x 0.38 s (control.parked on be32), slowest of 1 run, run 43010180943.
foreach(control IN ITEMS left parked pad)
  set(input phaser-${control})
  set(device lphaser)
  if(control STREQUAL "pad")
    set(input phaser-parked)
    set(device pad)
  endif()
  set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
    -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=port1 -DNAME=light_phaser
    -DMACHINE=sms -DREGION=ntsc-u -DPORT1=${device} -DINPUT=${PROJECT_BINARY_DIR}/tests/${input}.input
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/light_phaser.sms -DFRAMES=${lp_total}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv -DOUT=${fixtures_out}/light_phaser.${control}.txt
    -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME fixtures.light_phaser.control.${control}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# The Terebi Oekaki fixture's per-frame input script: one record a frame, the pen (p1 bit 4) and the
# aim supplied only on the frames the program measures. The program's first wait lands on frame 2
# (the set-up frame's flag may not be raised, as for the light_phaser fixture), so the pen is down on
# frame 2 (the touching read), up on frame 3 (the up read) and frame 5 (the held read with the pen
# up), and down on frames 4, 6 and 7 with the aim the X and Y samples read; the frames after 7 are
# idle while the mailbox finishes. A record is the runner's full 35-byte form; a shorter line exits 2.
set(terebi_zero "+00000")
set(terebi_body "")
foreach(frame RANGE 1 10)
  set(terebi_pen 0)
  set(terebi_x 0)
  set(terebi_y 0)
  if(frame EQUAL 2 OR frame EQUAL 4)
    set(terebi_pen 1)
    set(terebi_x 100)
    set(terebi_y 50)
  elseif(frame EQUAL 6)
    set(terebi_pen 1)
    set(terebi_x 1)
    set(terebi_y 50)
  elseif(frame EQUAL 7)
    set(terebi_pen 1)
    set(terebi_x 256)
    set(terebi_y 50)
  endif()
  sports_axis(terebi_xs ${terebi_x})
  sports_axis(terebi_ys ${terebi_y})
  if(terebi_pen)
    set(terebi_p1 10)
  else()
    set(terebi_p1 00)
  endif()
  string(APPEND terebi_body
    "p1=${terebi_p1} p2=00 pause=0 reset=0 start=0 x1=${terebi_xs} y1=${terebi_ys} x2=${terebi_zero} y2=${terebi_zero}\n")
endforeach()
file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/terebi.input CONTENT "${terebi_body}" NEWLINE_STYLE UNIX @ONLY)

# Fault prevented: a board that runs the Terebi image as ROM-only, a $6000 write that latches the
# wrong axis or drops the clamp, a $8000 that synthesizes the BUSY bit 7 its comment describes, a
# $A000 that returns 0 with the pen up instead of the latched sample, or a page that does not mirror
# $0000 at $4000. The image's digest is registered in tests/built/expected.txt; its eight records
# then report the two pen states, the Y and X samples, the held sample, the two X clamps and the
# mirror pair, and every record is judged against the rows in tests/diag/expected.csv.
# Timeout: 20 s floor; one 10-frame run of an 8 KiB image, provisional.
cogmaster_add_test(NAME fixtures.terebi.mailbox
  COMMAND ${CMAKE_COMMAND} ${fixtures_mailbox} -DNAME=terebi -DMACHINE=sg1000
    -DPROFILE=sg1000 -DPORT1=lphaser -DINPUT=${PROJECT_BINARY_DIR}/tests/terebi.input
    -DFRAMES=10 -DWANT_RECORDS=8
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/terebi.bin
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/terebi.sg1000.txt -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a judge that passes what it should fail. Each control
# runs the mapper_sega fixture through the judge and must fail with exit 1
# and its own message: a CSV copy with one value changed, a copy missing one
# row, and a run cut after one frame, before the ROM reports done.
set_property(DIRECTORY ${PROJECT_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv)
file(READ ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv fixtures_csv)
string(REGEX REPLACE "(\nmapper_sega,03:[^,]*,[^,]*,)5AF3," "\\15AF4," fixtures_wrong
  "${fixtures_csv}")
string(REGEX REPLACE "\nmapper_sega,02:[^\n]*" "" fixtures_missing "${fixtures_csv}")
string(REGEX REPLACE "(\nvdp_lines_192,01:[^,]*,[^,]*,)0006," "\\10005," fixtures_wrong "${fixtures_wrong}")
string(REGEX REPLACE "\nvdp_lines_192,02:[^\n]*" "" fixtures_missing "${fixtures_missing}")
string(REGEX REPLACE "(\nvdp_vtable_192,02:[^,]*,ntsc,)848D," "\\1848E," fixtures_wrong "${fixtures_wrong}")
string(REGEX REPLACE "\nvdp_vtable_192,02:[^\n]*" "" fixtures_missing "${fixtures_missing}")
string(REGEX REPLACE "(\npause_nmi_192,01:[^,]*,ntsc,)[0-9A-F]+-[0-9A-F]+," "\\10000-0001," fixtures_wrong "${fixtures_wrong}")
string(REGEX REPLACE "\npause_nmi_192,02:[^\n]*" "" fixtures_missing "${fixtures_missing}")
# The VDP timing record's range moves below every value the image can report, so the judge must
# refuse it: the unmodified row is 0015-0020 and the run reports 001E.
string(REGEX REPLACE "(\nvdp_timing_sms2,00:[^,]*,ntsc,)[0-9A-F]+-[0-9A-F]+," "\\10000-0001," fixtures_wrong "${fixtures_wrong}")
# The three remaining profiles' record 00 ranges move below every value they report, so each
# profile's wrong-value control must fail with "outside its row".
string(REGEX REPLACE "(\nvdp_timing_sms1,00:[^,]*,ntsc,)[0-9A-F]+-[0-9A-F]+," "\\10000-0001," fixtures_wrong "${fixtures_wrong}")
string(REGEX REPLACE "(\nvdp_timing_jp,00:[^,]*,ntsc,)[0-9A-F]+-[0-9A-F]+," "\\10000-0001," fixtures_wrong "${fixtures_wrong}")
string(REGEX REPLACE "(\nvdp_timing_gg,00:[^,]*,ntsc,)[0-9A-F]+-[0-9A-F]+," "\\10000-0001," fixtures_wrong "${fixtures_wrong}")
file(WRITE ${fixtures_out}/wrong_value.csv "${fixtures_wrong}")
file(WRITE ${fixtures_out}/missing_row.csv "${fixtures_missing}")
string(REPLACE ";" "\;" fixtures_inner_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
foreach(rom IN ITEMS mapper_sega vdp_lines_192 vdp_vtable_192 pause_nmi_192)
  set(prefix fixtures.judge)
  set(profile sms-export)
  set(script "")
  if(rom STREQUAL "vdp_lines_192")
    set(prefix fixtures.vdp_lines.judge)
    set(profile ntsc)
  elseif(rom STREQUAL "vdp_vtable_192")
    set(prefix fixtures.vdp_vtable.judge)
    set(profile ntsc)
  elseif(rom STREQUAL "pause_nmi_192")
    set(prefix fixtures.pause_nmi.judge)
    set(profile ntsc)
  endif()
  foreach(control IN ITEMS wrong_value missing_row hang)
    set(csv ${fixtures_out}/${control}.csv)
    set(frames 120)
    if(rom STREQUAL "pause_nmi_192")
      # The script holds exactly the frames of the run; the one-frame hang needs none.
      set(frames 40)
      set(script -DINPUT=${pause_input})
    endif()
    if(control STREQUAL "wrong_value")
      set(regex "outside its row")
    elseif(control STREQUAL "missing_row")
      set(regex "has no row")
    else()
      set(csv ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv)
      set(frames 1)
      set(script "")
      set(regex "[(]hang[)]")
    endif()
    set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
      -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=${profile}
      -DNAME=${rom} -DIMAGE=${COGMASTER_FIXTURES_DIR}/${rom}.sms -DFRAMES=${frames} ${script}
      -DCSV=${csv} -DOUT=${fixtures_out}/${rom}.${control}.txt -P ${CMAKE_CURRENT_LIST_FILE})
    string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
    # Timeout: 10 s floor; 2 x 0.02 s, slowest of 2 runs, run 39376644025, provisional.
    cogmaster_add_test(NAME ${prefix}.${control}
      COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=${regex}"
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS fixtures portable TIMEOUT 10)
  endforeach()
endforeach()

# Fault prevented: a judge that accepts a VDP timing record outside its row. The same SMS2 image
# runs against a CSV copy whose record 00 range is 0000-0001, below every value the image reports,
# so the judge must exit 1 with "outside its row".
set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=ntsc
  -DNAME=vdp_timing_sms2 -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms2.sms -DFRAMES=40
  -DCSV=${fixtures_out}/wrong_value.csv -DOUT=${fixtures_out}/vdp_timing_sms2.wrong_value.txt
  -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.vdp_timing.judge.wrong_value.sms2
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a page pin that is absent, duplicated or swapped, so a page compared with
# its own pin passes. The test reads the lane hash file's two pinned rows, refuses a missing
# or equal pair, and requires the page-1 run against the page-2 pin to fail with "hash mismatch".
cogmaster_add_test(NAME fixtures.vdp_timing.page_control.sms2
  COMMAND ${CMAKE_COMMAND} -DCASE=page_control -DNAME=vdp_timing_sms2
    -DHASHES=${PROJECT_BINARY_DIR}/hashes.txt
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms2.sms
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DCHECK=${PROJECT_SOURCE_DIR}/tests/cmake/check_hash.cmake
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)
set_tests_properties(fixtures.vdp_timing.page_control.sms2 PROPERTIES DEPENDS runner.hashes_file)

# Fault prevented: a judge that accepts a VDP timing record outside its row on the SMS1, the
# Japanese SMS or the Game Gear. Each image runs against the CSV copy whose record 00 range is
# 0000-0001, below every value it reports, so the judge must exit 1 with "outside its row".
# The emulator is inserted quoted at each command, not in the shared list: expanding a list
# variable here unquoted resolves the escaped semicolons that keep wasmtime's --dir preopen
# inside one argument of the inner command, so on the wasm32 lane the guest cannot read the image.
set(vdp_wrong -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run>
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=ntsc
  -DCSV=${fixtures_out}/wrong_value.csv)
set(cmd ${CMAKE_COMMAND} ${vdp_wrong} "-DEMULATOR=${fixtures_inner_emulator}"
  -DNAME=vdp_timing_sms1 -DMACHINE=sms1 -DVIDEO=sms
  -DINPUT=${pause_input} -DWANT_RECORDS=16
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms1.sms -DFRAMES=40
  -DOUT=${fixtures_out}/vdp_timing_sms1.wrong_value.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.vdp_timing.judge.wrong_value.sms1
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)
set(cmd ${CMAKE_COMMAND} ${vdp_wrong} "-DEMULATOR=${fixtures_inner_emulator}"
  -DNAME=vdp_timing_jp -DMACHINE=sms -DVIDEO=sms
  -DREGION=ntsc-j -DINPUT=${pause_input} -DWANT_RECORDS=16
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_jp.sms -DFRAMES=40
  -DOUT=${fixtures_out}/vdp_timing_jp.wrong_value.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.vdp_timing.judge.wrong_value.sms-jp
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)
set(cmd ${CMAKE_COMMAND} ${vdp_wrong} "-DEMULATOR=${fixtures_inner_emulator}"
  -DNAME=vdp_timing_gg -DMACHINE=gg -DVIDEO=sms
  -DWANT_RECORDS=16
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_gg.gg -DFRAMES=40
  -DOUT=${fixtures_out}/vdp_timing_gg.wrong_value.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.vdp_timing.judge.wrong_value.gg
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a page pin that is absent, duplicated or swapped on any profile, so a page
# compared with its own pin passes. Each control reads that profile's two pinned rows, refuses
# a missing or equal pair, and requires the page-1 run against the page-2 pin to fail with
# "hash mismatch". The Game Gear's page 2 has zero valid records and still renders; its control
# also pins the native 160x144 crop, which is the only view that shows the LCD window.
foreach(spec IN ITEMS "vdp_timing_sms1|sms1|sms1|sms|ntsc-u|sms"
    "vdp_timing_jp|sms-jp|sms|sms|ntsc-j|sms"
    "vdp_timing_gg|gg|gg|sms|ntsc-u|gg")
  string(REPLACE "|" ";" spec "${spec}")
  list(GET spec 0 pc_rom)
  list(GET spec 1 pc_profile)
  list(GET spec 2 pc_machine)
  list(GET spec 3 pc_video)
  list(GET spec 4 pc_region)
  list(GET spec 5 pc_ext)
  set(pc_crop "")
  if(pc_profile STREQUAL "gg")
    set(pc_crop -DCROP0=${COGMASTER_VDP_TIMING_GG_CROP_PAGE0_SHA256}
      -DCROP1=${COGMASTER_VDP_TIMING_GG_CROP_PAGE1_SHA256})
  endif()
  cogmaster_add_test(NAME fixtures.vdp_timing.page_control.${pc_profile}
    COMMAND ${CMAKE_COMMAND} -DCASE=page_control -DNAME=${pc_rom}
      -DPROFILE=${pc_profile} -DMACHINE=${pc_machine} -DVIDEO=${pc_video}
      -DREGION=${pc_region} -DEXT=${pc_ext} ${pc_crop}
      -DHASHES=${PROJECT_BINARY_DIR}/hashes.txt
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/${pc_rom}.${pc_ext}
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DCHECK=${PROJECT_SOURCE_DIR}/tests/cmake/check_hash.cmake
      -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
      -P ${CMAKE_CURRENT_LIST_FILE}
    LABELS fixtures portable TIMEOUT 20)
  set_tests_properties(fixtures.vdp_timing.page_control.${pc_profile}
    PROPERTIES DEPENDS runner.hashes_file)
endforeach()

# Fault prevented: a latch that is claimed but never observed, so a per-line or immediate write
# passes. The image writes R9=8 at line 100 of frame 60 and restores it at line 0 of frame 61;
# the hold requires frame 60 to equal frame 59, frame 61 to be the pinned scroll and frame 62 to
# be the baseline again, and derives the CSV row's one-field delay from those frames.
# Timeout: 20 s floor; provisional until measured.
cogmaster_add_test(NAME fixtures.vdp_timing.latch.sms2
  COMMAND ${CMAKE_COMMAND} -DCASE=latch -DNAME=vdp_timing_sms2
    -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DEXPECT=hold
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms2.sms
    -DBASE=${COGMASTER_VDP_TIMING_LATCH_BASE_SHA256}
    -DSCROLLED=${COGMASTER_VDP_TIMING_LATCH_SCROLLED_SHA256}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a frame-60 pin that is frozen and cannot catch a scroll in the write frame.
# The control build writes R9 in the vblank before the field latch, so its frame 60 is the
# scrolled picture and frames 59 and 61 are the baseline; a frozen pin would fail the early
# scroll, and a scroll that persists would fail the frame-61 baseline.
# Timeout: 20 s floor; provisional until measured.
cogmaster_add_test(NAME fixtures.vdp_timing.latch.control
  COMMAND ${CMAKE_COMMAND} -DCASE=latch -DNAME=vdp_timing_latch_control
    -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DEXPECT=early
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_latch_control.sms
    -DBASE=${COGMASTER_VDP_TIMING_LATCH_BASE_SHA256}
    -DSCROLLED=${COGMASTER_VDP_TIMING_LATCH_CONTROL_SCROLLED_SHA256}
    -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_emulator}"
    -P ${CMAKE_CURRENT_LIST_FILE}
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: a Game Gear page-2 row that reads as a value, so the zero-valid page's six
# ---- rows could pass as measurements. The CSV copy removes the ! from record 0A, and the Game
# Gear image (which writes 0A invalid) must fail with the invalid-record message.
file(READ ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv vdp_gg_flag_csv)
string(REGEX REPLACE "(vdp_timing_gg,0A:[^,]*,ntsc,)0000!" "\\10000" vdp_gg_flag "${vdp_gg_flag_csv}")
file(WRITE ${fixtures_out}/vdp_timing_gg_invalid_flag.csv "${vdp_gg_flag}")
set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=ntsc
  -DNAME=vdp_timing_gg -DMACHINE=gg -DVIDEO=sms -DWANT_RECORDS=16
  -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_gg.gg -DFRAMES=40
  -DCSV=${fixtures_out}/vdp_timing_gg_invalid_flag.csv
  -DOUT=${fixtures_out}/vdp_timing_gg.invalid_flag.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME fixtures.vdp_timing.judge.gg_invalid_flag
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1
    "-DREGEX=record 0A is marked invalid but its row expects a value"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: an invalid-record rule that cannot fail in either direction. One CSV copy
# removes the trailing ! from record 07 (the record is invalid but the row would expect a
# value); the other adds one to record 00 (the record is valid but the row would mark it
# invalid). Each must fail with its own message naming the record.
file(READ ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv vdp_flag_csv)
string(REGEX REPLACE "(vdp_timing_sms2,07:[^,]*,ntsc,)0000!" "\\10000" vdp_flag_invalid "${vdp_flag_csv}")
string(REGEX REPLACE "(vdp_timing_sms2,00:[^,]*,ntsc,)0032-0045," "\\10032-0045!," vdp_flag_valid "${vdp_flag_csv}")
file(WRITE ${fixtures_out}/flag_invalid.csv "${vdp_flag_invalid}")
file(WRITE ${fixtures_out}/flag_valid.csv "${vdp_flag_valid}")
foreach(spec IN ITEMS "invalid_flag;flag_invalid;record 07 is marked invalid but its row expects a value"
    "valid_flag;flag_valid;record 00 is valid but its row marks it invalid")
  string(REPLACE ";" ";" spec "${spec}")
  list(GET spec 0 flag_case)
  list(GET spec 1 flag_csv)
  list(GET spec 2 flag_regex)
  set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
    -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=ntsc
    -DNAME=vdp_timing_sms2 -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u
    -DINPUT=${pause_input} -DWANT_RECORDS=16
    -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms2.sms -DFRAMES=40
    -DCSV=${fixtures_out}/${flag_csv}.csv -DOUT=${fixtures_out}/vdp_timing_sms2.${flag_case}.txt
    -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME fixtures.vdp_timing.judge.${flag_case}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=${flag_regex}"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# Fault prevented: a count field that exceeds or falls short of the sixteen written records
# while the per-row bijection alone would pass a duplicate. One control duplicates a record
# line, the other drops one; both must fail with "record lines".
foreach(mode IN ITEMS high low)
  set(cmd ${CMAKE_COMMAND} -DCASE=count_control -DMODE=${mode}
    -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
    -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
    -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake
    -DNAME=vdp_timing_sms2 -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_timing_sms2.sms
    -DINPUT=${pause_input} -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
    -DOUT=${fixtures_out}/vdp_timing_sms2.count_${mode}.txt
    -P ${CMAKE_CURRENT_LIST_FILE})
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME fixtures.vdp_timing.judge.count_${mode}
    COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=record lines"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS fixtures portable TIMEOUT 10)
endforeach()

# Fault prevented: a PAL image that passes on an NTSC run. The 192-line image runs at --region ntsc-u
# and is judged against the PAL rows: the line count reads 262 against 313 and the sum 33,933 against
# 44,838, so the judge must fail.
set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=pal -DREGION=ntsc-u
  -DNAME=vdp_vtable_192 -DIMAGE=${COGMASTER_FIXTURES_DIR}/vdp_vtable_192.sms -DFRAMES=30
  -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
  -DOUT=${fixtures_out}/vdp_vtable_192.wrong_profile.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
# Timeout: 10 s floor; 2 x 0.16 s, slowest of 1 run (9 lanes), run 43117518796.
cogmaster_add_test(NAME fixtures.vdp_vtable.control.wrong_profile
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 10)

# Fault prevented: a PAL Pause image that passes on an NTSC run. The PAL image at --region ntsc-u is
# judged against the PAL band: the NMI comes 34,884 ticks sooner, so n reads about 150 bodies short.
set(cmd ${CMAKE_COMMAND} -DCASE=mailbox -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
  -DRUN=$<TARGET_FILE:cogmaster-run> "-DEMULATOR=${fixtures_inner_emulator}"
  -DJUDGE=${PROJECT_SOURCE_DIR}/tests/cmake/mailbox.cmake -DPROFILE=pal -DREGION=ntsc-u
  -DNAME=pause_nmi_192 -DIMAGE=${COGMASTER_FIXTURES_DIR}/pause_nmi_192.sms -DFRAMES=40
  -DINPUT=${pause_input} -DCSV=${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
  -DOUT=${fixtures_out}/pause_nmi_192.wrong_profile.txt -P ${CMAKE_CURRENT_LIST_FILE})
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
# Timeout: 20 s floor; 2 x 0.45 s, slowest of 1 run (9 lanes), run 43117518796.
cogmaster_add_test(NAME fixtures.pause_nmi.control.wrong_profile
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=outside its row"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures portable TIMEOUT 20)

# Fault prevented: an assembler pin that accepts a tarball other than the
# pinned one. A local tarball checked against the wla-dx row's digest must
# fail the download step with a hash mismatch; file:// needs no network.
set(fixtures_tamper ${PROJECT_BINARY_DIR}/tests/wla-pin)
file(MAKE_DIRECTORY ${fixtures_tamper})
file(WRITE ${fixtures_tamper}/payload.txt "not the pinned WLA-DX tarball\n")
file(ARCHIVE_CREATE OUTPUT ${fixtures_tamper}/tampered.tar.gz PATHS ${fixtures_tamper}/payload.txt
  FORMAT gnutar COMPRESSION GZip)
set(fixtures_url "file://${fixtures_tamper}/tampered.tar.gz")
if(NOT fixtures_tamper MATCHES "^/")
  set(fixtures_url "file:///${fixtures_tamper}/tampered.tar.gz")
endif()
file(CONFIGURE OUTPUT ${fixtures_tamper}/pins.txt
  CONTENT "wla-dx 0 ${fixtures_url} ${COGMASTER_WLA_SHA256}\n" @ONLY NEWLINE_STYLE UNIX)
set(cmd ${CMAKE_COMMAND} -DNAME=wla-dx -DPINS=${fixtures_tamper}/pins.txt
  -DDEST=${fixtures_tamper}/download -P ${PROJECT_SOURCE_DIR}/cmake/WlaDx.cmake)
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
# Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME fixtures.wla_pin.self_test
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cmd}" -DCODE=1 "-DREGEX=[Hh]ash|EXPECTED_HASH|mismatch"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
  LABELS fixtures TIMEOUT 10)
