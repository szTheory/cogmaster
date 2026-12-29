# The libretro core: its vendored header, its .info claims, and the core
# called in-process as a frontend calls it.
#
# Run as a script (cmake -DCASE=bios ... -P tests.cmake), this file is the BIOS boot check; include()d by
# tests/tests.cmake, it registers the libretro tests.
if(CMAKE_SCRIPT_MODE_FILE)
  # The two paged BIOS images the no-content legs boot, the headerless SG-1000 image the
  # machine-resolution leg runs, and the synthetic Game Gear BIOS and cartridge the fixture leg
  # boots. Required, so a registration that forgets one cannot silently drop a leg.
  foreach(var PAGED128 PAGED256 SG_IMAGE BIOS_GG GG_CART_BIOS)
    if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
      message(FATAL_ERROR "bios: -D${var} is required")
    endif()
  endforeach()
  # The runner's frame digest of the cartridge at frame K with the given runner options.
  function(runner_digest var cart)
    execute_process(COMMAND ${EMULATOR} ${RUN} ${cart} --frames ${K} --hash ${ARGN}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "^frame ${K} sha256 ([0-9a-f]+)\n$")
      message(FATAL_ERROR "cogmaster-run ${cart} ${ARGN}: exit ${rc}\n${out}${err}")
    endif()
    set(${var} ${CMAKE_MATCH_1} PARENT_SCOPE)
  endfunction()
  # The runner's frame digest of the BIOS at frame K with no content, and any extra runner options.
  function(runner_digest_bios var bios)
    execute_process(COMMAND ${EMULATOR} ${RUN} --boot bios --bios ${bios} --frames ${K} --hash
        ${ARGN}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "^frame ${K} sha256 ([0-9a-f]+)\n$")
      message(FATAL_ERROR "cogmaster-run --boot bios --bios <image> ${ARGN}: exit ${rc}\n${out}${err}")
    endif()
    set(${var} ${CMAKE_MATCH_1} PARENT_SCOPE)
  endfunction()
  # The runner's frame digest of the synthetic no-cartridge BIOS at frame K, with no content.
  function(runner_digest_nocart var)
    runner_digest_bios(${var} ${NOCART} ${ARGN})
    set(${var} ${${var}} PARENT_SCOPE)
  endfunction()
  # One leg: the module under the host with a boot option, a region option and a system folder must
  # deliver digest, ask for the folder calls times and log lines lines holding word.
  # An optional ninth argument sets the Game Gear mode option; it is automatic when a leg names none.
  function(leg cart digest boot region dir calls lines word)
    set(gg_mode auto)
    if(ARGC GREATER 8)
      set(gg_mode ${ARGV8})
    endif()
    execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} bios ${cart} ${K} ${digest} ${boot} ${region}
        "${dir}" ${calls} ${lines} "${word}" ${gg_mode}
      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "boot ${boot}, region ${region}, folder ${dir}: exit ${rc}\n${out}${err}")
    endif()
  endfunction()
  # The four file names are the .info's, read from the built file and never typed here.
  file(STRINGS "${INFO}" firmware REGEX "^firmware[0-9]+_path = ")
  set(names "")
  foreach(line IN LISTS firmware)
    string(REGEX REPLACE "^[^\"]*\"([^\"]*)\"$" "\\1" name "${line}")
    list(APPEND names ${name})
  endforeach()
  list(LENGTH names count)
  if(NOT count EQUAL 4)
    message(FATAL_ERROR "${INFO}: expected four firmware paths, got '${names}'")
  endif()
  list(GET names 0 file_U)
  list(GET names 1 file_E)
  list(GET names 2 file_J)
  list(GET names 3 file_gg)
  set(K 1)
  # A file that is not one of the sizes the library boots from: three bytes, and one over the read
  # cap. The Game Gear folder's file is the one accepted size the Master System files are not: a
  # 1024-byte image.
  string(REPEAT "b" 262144 over)
  string(REPEAT "a" 1023 gg_bytes)
  file(REMOVE_RECURSE "${OUT}")
  foreach(folder IN ITEMS only_U only_E only_J hostile over empty nocart_U nocart_E nocart_J
      paged_U paged_U256 gg gg_short gg_fixture)
    file(MAKE_DIRECTORY "${OUT}/${folder}")
  endforeach()
  foreach(owner IN ITEMS U E J)
    foreach(region IN ITEMS U E J)
      if(owner STREQUAL region)
        file(COPY_FILE "${BIOS}" "${OUT}/only_${owner}/${file_${region}}")
      else()
        file(CONFIGURE OUTPUT "${OUT}/only_${owner}/${file_${region}}" CONTENT "ab" NEWLINE_STYLE UNIX @ONLY)
      endif()
    endforeach()
  endforeach()
  foreach(region IN ITEMS U E J)
    file(CONFIGURE OUTPUT "${OUT}/hostile/${file_${region}}" CONTENT "ab" NEWLINE_STYLE UNIX @ONLY)
    file(CONFIGURE OUTPUT "${OUT}/over/${file_${region}}" CONTENT "${over}" NEWLINE_STYLE UNIX @ONLY)
  endforeach()
  # The Game Gear name in the hostile folder too, so every name the adapter reads has a wrong-sized
  # file beside the right ones.
  file(CONFIGURE OUTPUT "${OUT}/hostile/${file_gg}" CONTENT "ab" NEWLINE_STYLE UNIX @ONLY)
  # The Game Gear folder holds the one size a Game Gear accepts; the short one is refused.
  file(CONFIGURE OUTPUT "${OUT}/gg/${file_gg}" CONTENT "${gg_bytes}" NEWLINE_STYLE UNIX @ONLY)
  file(CONFIGURE OUTPUT "${OUT}/gg_short/${file_gg}" CONTENT "ab" NEWLINE_STYLE UNIX @ONLY)
  # The fixture folder holds the owned synthetic 1 KiB BIOS copied as bios.gg, so the adapter reads
  # the same image the runner's Game Gear license-screen digest comes from.
  file(COPY_FILE "${BIOS_GG}" "${OUT}/gg_fixture/${file_gg}")
  file(SIZE "${OUT}/over/${file_U}" size)
  file(SIZE "${OUT}/only_E/${file_J}" tiny)
  file(SIZE "${OUT}/only_J/${file_J}" good)
  file(SIZE "${OUT}/gg/${file_gg}" gg_size)
  file(SIZE "${OUT}/gg_short/${file_gg}" gg_short_size)
  file(SIZE "${OUT}/gg_fixture/${file_gg}" fixture_size)
  if(NOT size EQUAL 262145 OR NOT tiny EQUAL 3 OR NOT good EQUAL 8192 OR
      NOT gg_size EQUAL 1024 OR NOT gg_short_size EQUAL 3 OR NOT fixture_size EQUAL 1024)
    message(FATAL_ERROR "the test folders hold files of ${size}, ${tiny}, ${good}, ${gg_size}, ${gg_short_size} and ${fixture_size} bytes, not 262145, 3, 8192, 1024, 3 and 1024")
  endif()
  # The no-cartridge folders hold the synthetic BIOS under the export and PAL names, so a
  # no-content boot reads them exactly as a real user's system folder would.
  file(COPY_FILE "${NOCART}" "${OUT}/nocart_U/${file_U}")
  file(COPY_FILE "${NOCART}" "${OUT}/nocart_E/${file_E}")
  file(COPY_FILE "${NOCART}" "${OUT}/nocart_J/${file_J}")
  # The paged folders hold the 128 KiB and 256 KiB images under the export name, so a no-content
  # BIOS boot reads them exactly as a real user's system folder would.
  file(COPY_FILE "${PAGED128}" "${OUT}/paged_U/${file_U}")
  file(COPY_FILE "${PAGED256}" "${OUT}/paged_U256/${file_U}")
  # What the runner shows: the BIOS frame and the fast frame at K for each region. The two must differ, or
  # a leg that fell back to the fast boot would pass as a BIOS boot.
  set(flag_U ntsc-u)
  set(flag_E pal)
  set(flag_J ntsc-j)
  runner_digest(fast_auto "${CART}")
  runner_digest(bios_auto "${CART}" --boot bios --bios "${BIOS}")
  runner_digest(fast_gg "${GG_CART}")
  # What the runner shows with the 1024-byte Game Gear BIOS: the GG cartridge with the BIOS booted,
  # and the no-content Game Gear boot with no cartridge at all.
  runner_digest(bios_gg "${GG_CART}" --machine gg --boot bios --bios "${OUT}/gg/${file_gg}")
  runner_digest_bios(bios_gg_nocart "${OUT}/gg/${file_gg}" --machine gg)
  # What the runner shows for the owned synthetic pair: the fixture BIOS booting the fixture
  # cartridge, at the license frame the BIOS holds static before its $3E hand-off.
  execute_process(COMMAND ${EMULATOR} ${RUN} ${GG_CART_BIOS} --machine gg --boot bios
      --bios "${BIOS_GG}" --frames 4 --hash
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT out MATCHES "frame 4 sha256 ([0-9a-f]+)")
    message(FATAL_ERROR "cogmaster-run --machine gg --boot bios --frames 4: exit ${rc}\n${out}${err}")
  endif()
  set(bios_gg_license ${CMAKE_MATCH_1})
  # What the runner shows for the headerless SG-1000 image, which its .sg name resolves.
  runner_digest(sg_fast "${SG_IMAGE}")
  foreach(region IN ITEMS U E J)
    runner_digest(fast_${region} "${CART}" --region ${flag_${region}})
    runner_digest(bios_${region} "${CART}" --region ${flag_${region}} --boot bios --bios "${BIOS}")
    if(bios_${region} STREQUAL fast_${region})
      message(FATAL_ERROR "the BIOS and fast frames hash alike at frame ${K} for ${region}")
    endif()
  endforeach()
  if(bios_auto STREQUAL fast_auto)
    message(FATAL_ERROR "the BIOS and fast frames hash alike at frame ${K}")
  endif()
  # What the runner shows for the synthetic BIOS with no cartridge at all.
  runner_digest_nocart(bios_nocart_auto)
  runner_digest_nocart(bios_nocart_pal --region pal)
  # What the runner shows for the 128 KiB and 256 KiB paged images with no cartridge at all.
  runner_digest_bios(bios_paged_128 "${PAGED128}")
  runner_digest_bios(bios_paged_256 "${PAGED256}")
  # The right file gives the runner's BIOS frame with no log line; with the option at its default, or with
  # any other file wrong-sized, the folder is not read, or the file the region names is the one refused.
  leg("${CART}" ${bios_auto} bios auto "${OUT}/only_U" 1 0 -)
  foreach(owner IN ITEMS U E J)
    foreach(region IN ITEMS U E J)
      if(owner STREQUAL region)
        leg("${CART}" ${bios_${region}} bios ${flag_${region}} "${OUT}/only_${owner}" 1 0 -)
      else()
        leg("${CART}" ${fast_${region}} bios ${flag_${region}} "${OUT}/only_${owner}" 1 1 "${file_${region}}")
      endif()
    endforeach()
  endforeach()
  leg("${CART}" ${fast_auto} fast auto "${OUT}/only_U" 0 0 -)
  leg("${CART}" ${fast_auto} fast auto "${OUT}/hostile" 0 0 -)
  leg("${CART}" ${fast_auto} bios auto "${OUT}/empty" 1 1 "${file_U}")
  leg("${CART}" ${fast_auto} bios auto "${OUT}/over" 1 1 "${file_U}")
  leg("${CART}" ${fast_auto} bios auto @null 1 1 "${file_U}")
  leg("${CART}" ${fast_auto} bios auto @empty 1 1 "${file_U}")
  leg("${CART}" ${fast_auto} bios auto @long 1 1 "${file_U}")
  leg("${CART}" ${fast_auto} bios auto "@false=${OUT}/only_U" 1 1 "${file_U}")
  leg("${GG_CART}" ${fast_gg} bios auto "${OUT}/only_U" 1 1 "${file_gg}")
  # A 1 KiB bios.gg in the folder: the Game Gear cartridge and the no-content Game Gear boot both
  # read it and show the runner's Game Gear BIOS frame with no line; the three-byte file is
  # refused and falls back with one line.
  leg("${GG_CART}" ${bios_gg} bios auto "${OUT}/gg" 1 0 -)
  leg(@nocontent-gg ${bios_gg_nocart} bios auto "${OUT}/gg" 1 0 -)
  # PAL on a Game Gear is an option its machine cannot take, so the retry drops it and the BIOS boots
  # in NTSC, matching the automatic digest with one folder call and no log line.
  leg(@nocontent-gg ${bios_gg_nocart} bios pal "${OUT}/gg" 1 0 -)
  leg("${GG_CART}" ${fast_gg} bios auto "${OUT}/gg_short" 1 1 "${file_gg}")
  # The owned synthetic pair in the folder: the fixture cartridge through the fixture BIOS shows the
  # runner's license-screen frame at the license frame, with one folder call and no log line.
  set(K 4)
  leg("${GG_CART_BIOS}" ${bios_gg_license} bios auto "${OUT}/gg_fixture" 1 0 -)
  set(K 1)
  # No content with the boot option at BIOS: the adapter applies the machine, region and TV
  # options and shows the runner's no-cartridge BIOS frame.
  leg(@nocontent ${bios_nocart_auto} bios auto "${OUT}/nocart_U" 1 0 -)
  # The PAL region option reaches lr_bios on a no-content boot, so a PAL user gets the E file.
  leg(@nocontent ${bios_nocart_pal} bios pal "${OUT}/nocart_E" 1 0 -)
  # The paged images under bios_U.sms: the adapter accepts the 128 KiB and 256 KiB sizes and shows
  # the runner's no-content frame for each.
  leg(@nocontent ${bios_paged_128} bios auto "${OUT}/paged_U" 1 0 -)
  leg(@nocontent ${bios_paged_256} bios auto "${OUT}/paged_U256" 1 0 -)
  # The FM option reaches a no-content BIOS boot exactly as it does a content load: Automatic
  # attaches the YM2413 on a Japanese console and Off detaches it, and On attaches it on an
  # export console. The state that carries the chip's block is the witness.
  execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} bios_fm "${OUT}/nocart_J" "${OUT}/nocart_U"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "no-content BIOS FM options: exit ${rc}\n${out}${err}")
  endif()
  # Fast boot with no content never reads the folder and still draws the SMS test card.
  leg(@nocontent ${TESTCARD_SMS} fast auto @null 0 0 -)
  # The GG machine option reaches lr_bios, which reads bios.gg from the folder, finds none there
  # and falls back to the GG test card with one line.
  leg(@nocontent-gg ${TESTCARD_GG} bios auto @null 1 1 "${file_gg}")
  # A PAL region with the Game Gear machine is a profile the library refuses; the refused
  # no-content BIOS must still give the GG test card and one line, not a failed load.
  leg(@nocontent-gg ${TESTCARD_GG} bios pal @null 1 1 "${file_gg}")
  # A valid BIOS with a Game Gear video mode on the SMS2 default is a profile the library refuses
  # too, even though the BIOS loaded. The retry is gated on no content, not on a refused BIOS, so
  # the BIOS still boots, in the machine's own SMS video, with no line.
  leg(@nocontent ${bios_nocart_auto} bios auto "${OUT}/nocart_U" 1 0 - gg)
  # An absent BIOS keeps the warn-and-fast-boot path with no content too: one folder call, one
  # line naming the U file, and the SMS test card.
  leg(@nocontent ${TESTCARD_SMS} bios auto @null 1 1 "${file_U}")
  # An SG-1000 is refused before the folder is read: no folder call, one line naming the machine,
  # and the runner's fast SG-1000 frame.
  leg("${SG_IMAGE}" ${sg_fast} bios auto "${OUT}/only_U" 0 1 "SG-1000")
  return()
endif()

set(libretro_scripts ${CMAKE_CURRENT_LIST_DIR}/../cmake)

# Fault prevented: the vendored libretro.h edited in place, so the core no
# longer builds against the API its notice and digest describe.
cogmaster_add_test(NAME libretro.vendored
  COMMAND ${CMAKE_COMMAND} -DCHECK=vendored -P ${libretro_scripts}/repository.cmake
  LABELS libretro TIMEOUT 10)

if(TARGET cogmaster_libretro)
  add_executable(cogmaster-test-screenshot ${PROJECT_SOURCE_DIR}/tests/retroarch/compare.c)
  add_executable(cogmaster-test-screenshot-fixture ${PROJECT_SOURCE_DIR}/tests/retroarch/oracle.c)
  cogmaster_warnings(cogmaster-test-screenshot)
  cogmaster_warnings(cogmaster-test-screenshot-fixture)
  set(screenshot ${PROJECT_BINARY_DIR}/tests/oracle.bmp)
  cogmaster_add_test(NAME libretro.screenshot.fixture
    COMMAND cogmaster-test-screenshot-fixture ${screenshot}
    LABELS libretro portable TIMEOUT 10)
  # Fault prevented: agreeing images hiding a wrong counter or scroll.
  set(screenshot_cmd ${CMAKE_COMMAND} -E env EXPECT_SCROLL=2
    ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:cogmaster-test-screenshot> ${screenshot} ${screenshot})
  string(REPLACE ";" "$<SEMICOLON>" screenshot_cmd "${screenshot_cmd}")
  cogmaster_add_test(NAME libretro.screenshot.oracle_control
    COMMAND ${CMAKE_COMMAND} "-DCMD=${screenshot_cmd}" -DCODE=1 "-DREGEX=oracle.*difference"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS libretro portable TIMEOUT 10)
  set_tests_properties(libretro.screenshot.oracle_control PROPERTIES DEPENDS libretro.screenshot.fixture)
  cogmaster_add_test(NAME libretro.screenshot.oracle
    COMMAND ${CMAKE_COMMAND} -E env EXPECT_SCROLL=0 ${CMAKE_CROSSCOMPILING_EMULATOR}
      $<TARGET_FILE:cogmaster-test-screenshot> ${screenshot} ${screenshot}
    LABELS libretro portable TIMEOUT 10)
  set_tests_properties(libretro.screenshot.oracle PROPERTIES DEPENDS libretro.screenshot.fixture)
  # Fault prevented: a comparator accepting a changed pixel at (7,3).
  set(flip_cmd ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:cogmaster-test-screenshot>
    ${screenshot} ${screenshot} --flip)
  string(REPLACE ";" "$<SEMICOLON>" flip_cmd "${flip_cmd}")
  cogmaster_add_test(NAME libretro.screenshot.pixel_control
    COMMAND ${CMAKE_COMMAND} "-DCMD=${flip_cmd}" -DCODE=1 "-DREGEX=first difference at 7,3:"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS libretro portable TIMEOUT 10)
  set_tests_properties(libretro.screenshot.pixel_control PROPERTIES DEPENDS libretro.screenshot.fixture)
  # Fault prevented: --flip on an image too small to hold the pixel it flips reporting equality after changing
  # nothing, and the helper relying on play.h to declare its fixed-width types.
  add_executable(cogmaster-test-compare ${PROJECT_SOURCE_DIR}/tests/retroarch/compare.c)
  cogmaster_warnings(cogmaster-test-compare)
  include(${CMAKE_CURRENT_LIST_DIR}/compare_cases.cmake)
  cogmaster_add_test(NAME retroarch.compare.small_image
    COMMAND ${COGMASTER_SH} ${compare_small_script} $<TARGET_FILE:cogmaster-test-compare> ${compare_small_files}
    LABELS libretro TIMEOUT 10)
  # The in-process frontend. It hashes the delivered frame with the runner's
  # SHA-256 and compares it with the same pinned card hash the runner's test
  # uses.
  add_executable(cogmaster-test-libretro-host
    ${CMAKE_CURRENT_LIST_DIR}/host.c ${PROJECT_SOURCE_DIR}/runner/sha256.c)
  target_include_directories(cogmaster-test-libretro-host PRIVATE
    ${PROJECT_SOURCE_DIR}/libretro ${PROJECT_SOURCE_DIR}/runner)
  target_link_libraries(cogmaster-test-libretro-host PRIVATE
    cogmaster::cogmaster cogmaster-host ${CMAKE_DL_LIBS})
  set_target_properties(cogmaster-test-libretro-host PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
  cogmaster_warnings(cogmaster-test-libretro-host)
  foreach(format xrgb8888 rgb565)
    set(module cogmaster_libretro)
    if(format STREQUAL "rgb565")
      set(module cogmaster_libretro_rgb565)
    endif()
    cogmaster_add_test(NAME libretro.controls.${format}
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:${module}> controls ${format}
      LABELS libretro portable TIMEOUT 60)
    cogmaster_add_test(NAME libretro.presentation.${format}
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:${module}> presentation ${format}
      LABELS libretro portable TIMEOUT 60)
  endforeach()
  # Fault prevented: a press-to-frame rule whose assertion cannot fail. The same
  # controls run with the press one run_one() late must fail its centre-pixel
  # check; expect_fail goes red if the control silently passes.
  set(late_cmd ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:cogmaster-test-libretro-host>
    $<TARGET_FILE:cogmaster_libretro> controls_late xrgb8888)
  string(REPLACE ";" "$<SEMICOLON>" late_cmd "${late_cmd}")
  cogmaster_add_test(NAME libretro.controls.late_control
    COMMAND ${CMAKE_COMMAND} "-DCMD=${late_cmd}" -DCODE=1 "-DREGEX=got == colour failed"
      -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
    LABELS libretro portable TIMEOUT 60)
  if(COGMASTER_FIXTURES)
    foreach(machine sms2 gg)
      # Fault prevented: save memory changes size, disappears on enable or is lost on Restart.
      cogmaster_add_test(NAME libretro.battery.${machine}
        COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro>
          battery ${PROJECT_BINARY_DIR}/fixtures/battery.sms ${machine}
        LABELS libretro portable TIMEOUT 60)
    endforeach()
    # Fault prevented: a frontend told saves are supported while the exported span differs from the
    # battery span, so RetroArch writes a file of the wrong size or none.
    foreach(span IN ITEMS "battery|battery.sms|sms2|32768" "eeprom|eeprom.gg|gg|128"
        "plain|boot_to_play.sms|sms2|0")
      string(REPLACE "|" ";" span "${span}")
      list(GET span 0 name)
      list(GET span 1 image)
      list(GET span 2 machine)
      list(GET span 3 length)
      cogmaster_add_test(NAME libretro.span.${name}
        COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro>
          span ${PROJECT_BINARY_DIR}/fixtures/${image} ${machine} ${length}
        LABELS libretro portable TIMEOUT 60)
    endforeach()
    # Fault prevented: a span guard that passes whatever length the core exports.
    set(span_cmd ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:cogmaster-test-libretro-host>
      $<TARGET_FILE:cogmaster_libretro> span ${PROJECT_BINARY_DIR}/fixtures/eeprom.gg gg 127)
    string(REPLACE ";" "$<SEMICOLON>" span_cmd "${span_cmd}")
    cogmaster_add_test(NAME libretro.span.self_test
      COMMAND ${CMAKE_COMMAND} "-DCMD=${span_cmd}" -DCODE=1 "-DREGEX=span mismatch"
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 60)
    # Fault prevented: the installed adapter refusing content or polling after a frame starts.
    foreach(adapter content)
      foreach(machine sms gg)
        set(module cogmaster_libretro)
        set(suffix "")
        set(name boot_to_play)
        set(input play.input)
        if(machine STREQUAL "gg")
          set(suffix .gg)
          set(name boot_to_play_gg)
          set(input play-gg.input)
        endif()
      cogmaster_add_test(NAME libretro.host.${adapter}${suffix}
        COMMAND ${CMAKE_COMMAND} -DCASE=play -DNAME=${name}
          -DINPUT=${PROJECT_BINARY_DIR}/tests/${input}
          -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/boot_to_play.${machine}
          -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
          -DORACLE=$<TARGET_FILE:cogmaster-test-play> -DRUN=$<TARGET_FILE:cogmaster-run>
          -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host> -DMODULE=$<TARGET_FILE:${module}>
          "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
          -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
        LABELS libretro portable TIMEOUT 60)
      endforeach()
    endforeach()
    # Fault prevented: the core delivers sound the library did not produce, or a different amount of it,
    # when the frontend registers only the batch callback, only the single-sample one, or both.
    foreach(sound IN ITEMS "psg_sweep|sms|300" "psg_sweep|gg|300" "boot_to_play|sms|60"
        "boot_to_play|gg|60")
      string(REPLACE "|" ";" sound "${sound}")
      list(GET sound 0 name)
      list(GET sound 1 machine)
      list(GET sound 2 frames)
      set(image_name ${name})
      if(machine STREQUAL "gg")
        set(name ${name}_gg)
      endif()
      cogmaster_add_test(NAME libretro.host.audio.${image_name}.${machine}
        COMMAND ${CMAKE_COMMAND} -DCASE=audio -DNAME=${name} -DMACHINE=${machine} -DFRAMES=${frames}
          -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/${image_name}.${machine}
          -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
          -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
          -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
          -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
        LABELS libretro portable TIMEOUT 10)
    endforeach()
    # Fault prevented: the core refusing or mis-paging a Korean board the runner plays: it loads the
    # headerless image with no option set and must show the runner's frame.
    set(korean_frame -DCASE=frame -DNAME=mapper_korean
      -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/mapper_korean.sms
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
      -DMODULE=$<TARGET_FILE:cogmaster_libretro>)
    cogmaster_add_test(NAME libretro.host.korean
      COMMAND ${CMAKE_COMMAND} ${korean_frame} "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: a frame mode that passes whatever frame the core draws. The same case with a
    # digest of zeros must fail naming the frame digest.
    string(REPLACE ";" "\;" korean_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
    set(korean_cmd ${CMAKE_COMMAND} ${korean_frame} "-DEMULATOR=${korean_emulator}" -DWRONG=1
      -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake)
    string(REPLACE ";" "$<SEMICOLON>" korean_cmd "${korean_cmd}")
    cogmaster_add_test(NAME libretro.host.korean_control
      COMMAND ${CMAKE_COMMAND} "-DCMD=${korean_cmd}" -DCODE=1 "-DREGEX=frame digest"
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 10)
    set_tests_properties(libretro.host.korean_control PROPERTIES DEPENDS libretro.host.korean)
    # Fault prevented: the core with the sg1000 option loading the SG-1000 board fixture as a Master
    # System, so a board's window regresses on the delivered frame without the runner noticing.
    cogmaster_add_test(NAME libretro.host.sgboard
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> sgboard
        ${PROJECT_BINARY_DIR}/fixtures/sg_board_castle.sg 60 ${COGMASTER_SG_BOARD_SHA256}
      LABELS libretro portable TIMEOUT 60)
    # Fault prevented: an sgboard mode that passes whatever frame the core delivers. The same run
    # with a digest of zeros must fail naming the frame digest.
    string(REPEAT "0" 64 sg_zero)
    set(sgboard_cmd ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:cogmaster-test-libretro-host>
      $<TARGET_FILE:cogmaster_libretro> sgboard ${PROJECT_BINARY_DIR}/fixtures/sg_board_castle.sg 60
      ${sg_zero})
    string(REPLACE ";" "$<SEMICOLON>" sgboard_cmd "${sgboard_cmd}")
    cogmaster_add_test(NAME libretro.host.sgboard.self_test
      COMMAND ${CMAKE_COMMAND} "-DCMD=${sgboard_cmd}" -DCODE=1 "-DREGEX=frame digest"
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 60)
    set_tests_properties(libretro.host.sgboard.self_test PROPERTIES DEPENDS libretro.host.sgboard)
    # A system folder holding a valid export BIOS, for the SC-3000 leg: the adapter must never read
    # it, because an SC-3000 has no BIOS. The file name is the built .info's, never typed here.
    file(STRINGS ${PROJECT_SOURCE_DIR}/libretro/cogmaster_libretro.info.in sc_firmware
      REGEX "^firmware0_path = ")
    string(REGEX REPLACE "^[^\"]*\"([^\"]*)\"$" "\\1" sc_bios_name "${sc_firmware}")
    file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/tests/libretro-sc3000-bios)
    string(REPEAT "a" 8192 sc_bios_bytes)
    file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/libretro-sc3000-bios/${sc_bios_name}
      CONTENT "${sc_bios_bytes}" NEWLINE_STYLE UNIX @ONLY)
    # Fault prevented: the sc3000 option not selecting the console, or a BIOS attached to an
    # SC-3000, which has none.
    # Timeout: 10 s floor; one 2 KiB load and no frames.
    cogmaster_add_test(NAME libretro.host.sc3000
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> sc3000
        ${PROJECT_BINARY_DIR}/tests/libretro-sc3000-bios
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: an exact 2 MiB body refused, or loaded without its board named, so the
    # board stays invisible to the frontend user. The exact 2 MiB body loads as the MkII Multicart
    # now, and the old "not modelled" refusal line is gone.
    # Timeout: 10 s floor; one 2 MiB load and no frames.
    cogmaster_add_test(NAME libretro.host.sc3000_length
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> sc3000_length
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: a refused load returning false with no line, so a frontend user who changed
    # the machine option and loaded a refused image sees a silent black screen. The line must carry
    # the runner's own token at the probe-failure, load-failure and board returns, including the
    # doubtful-scan sentence.
    # Timeout: 10 s floor; one 2 MiB, one 4 MiB-plus-one, one 8 KiB and one 64 KiB load, and no
    # frames.
    cogmaster_add_test(NAME libretro.host.refusal
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> refusal
        "accepted on the SC-3000 only" "the board scan is not sure about korean"
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: a refusal assertion that can never fail. The same run with a profile token
    # the adapter never logs must fail naming the failed check.
    # Timeout: 10 s floor; the same four loads, expected to fail.
    set(refusal_wrong_cmd ${CMAKE_CROSSCOMPILING_EMULATOR}
      $<TARGET_FILE:cogmaster-test-libretro-host> $<TARGET_FILE:cogmaster_libretro> refusal
      "no such console" "the board scan is not sure about korean")
    string(REPLACE ";" "$<SEMICOLON>" refusal_wrong_cmd "${refusal_wrong_cmd}")
    cogmaster_add_test(NAME libretro.host.refusal.self_test
      COMMAND ${CMAKE_COMMAND} "-DCMD=${refusal_wrong_cmd}" -DCODE=1 "-DREGEX=CHECK\\("
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 10)
    set_tests_properties(libretro.host.refusal.self_test PROPERTIES DEPENDS libretro.host.refusal)
    # Fault prevented: a board-refusal assertion that can never fail. The same run with a
    # doubtful-scan token the adapter never logs must fail naming the failed check.
    # Timeout: 10 s floor; the same four loads, expected to fail.
    set(refusal_board_cmd ${CMAKE_CROSSCOMPILING_EMULATOR}
      $<TARGET_FILE:cogmaster-test-libretro-host> $<TARGET_FILE:cogmaster_libretro> refusal
      "accepted on the SC-3000 only" "no such board")
    string(REPLACE ";" "$<SEMICOLON>" refusal_board_cmd "${refusal_board_cmd}")
    cogmaster_add_test(NAME libretro.host.refusal.board_control
      COMMAND ${CMAKE_COMMAND} "-DCMD=${refusal_board_cmd}" -DCODE=1 "-DREGEX=CHECK\\("
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 10)
    set_tests_properties(libretro.host.refusal.board_control
      PROPERTIES DEPENDS libretro.host.refusal)
    # Fault prevented: the keyboard poll gated on a joypad port, or a RETROK_* map that never
    # reaches the PPI, so a key is unreachable on a console whose ports hold nothing.
    # Timeout: 10 s floor; two 2 KiB loads and four frames.
    cogmaster_add_test(NAME libretro.host.keyboard
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> keyboard
        ${COGMASTER_FIXTURES_DIR}/sc3000_keyboard.sg ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: the tablet's pen and axes unreachable through the frontend, or a host that
    # reads the lightgun without setting the core's port option to the phaser, so the fixture's
    # mailbox never matches the runner's. The same terebi.bin the runner leg judges is loaded on the
    # SG-1000 with port 0 a lightgun and the port option lphaser.
    # Timeout: 20 s floor; one 8 KiB load and ten frames, provisional.
    cogmaster_add_test(NAME libretro.host.terebi
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> terebi
        ${COGMASTER_FIXTURES_DIR}/terebi.bin ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv
      LABELS libretro portable TIMEOUT 20)
    # Fault prevented: a terebi mode that passes whatever mailbox the fixture reports. The same run
    # against a CSV whose X-sample row holds a wrong value must fail naming that record.
    file(READ ${PROJECT_SOURCE_DIR}/tests/diag/expected.csv terebi_csv_text)
    string(REPLACE "terebi,04:x_sample,sg1000,0063," "terebi,04:x_sample,sg1000,0064,"
      terebi_csv_wrong "${terebi_csv_text}")
    file(CONFIGURE OUTPUT ${PROJECT_BINARY_DIR}/tests/terebi-wrong.csv
      CONTENT "${terebi_csv_wrong}" NEWLINE_STYLE UNIX @ONLY)
    set(terebi_wrong_cmd ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:cogmaster-test-libretro-host>
      $<TARGET_FILE:cogmaster_libretro> terebi ${COGMASTER_FIXTURES_DIR}/terebi.bin
      ${PROJECT_BINARY_DIR}/tests/terebi-wrong.csv)
    string(REPLACE ";" "$<SEMICOLON>" terebi_wrong_cmd "${terebi_wrong_cmd}")
    cogmaster_add_test(NAME libretro.host.terebi.self_test
      COMMAND ${CMAKE_COMMAND} "-DCMD=${terebi_wrong_cmd}" -DCODE=1 "-DREGEX=record 04="
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 20)
    set_tests_properties(libretro.host.terebi.self_test PROPERTIES DEPENDS libretro.host.terebi)
    # Fault prevented: a machine option missing a profile or resolving to the wrong work-RAM size,
    # so a console the loader supports is unreachable or sized wrong from the frontend.
    # Timeout: 10 s floor; six 2 KiB loads and no frames.
    cogmaster_add_test(NAME libretro.host.options
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> options
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: a foreign core's frame is not the core's own picture, because the oracle
    # digest is taken over a different byte stream than the runner's --hash. The runner's frame-60
    # digest of boot_to_play.sms is fed in as the expected value and the oracle mode must print it,
    # and the raw RGB444 triple dump must be exactly 256x192x3 bytes for mame_compare.
    file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
    set(oracle_script ${PROJECT_BINARY_DIR}/tests/libretro-oracle.cmake)
    file(CONFIGURE OUTPUT ${oracle_script} CONTENT [=[
foreach(var RUN HOST MODULE IMAGE RAW)
  if(NOT DEFINED ${var})
    message(FATAL_ERROR "oracle: -D${var} is required")
  endif()
endforeach()
# Both binaries are cross-compiled targets on an emulated lane, so each runs
# through the cross-compiling emulator (qemu-user on be32). Running the PowerPC
# ELF directly makes the shell try to execute it and the test fails with
# "ELF: not found", which is what the be32 lane caught.
execute_process(COMMAND ${EMULATOR} ${RUN} ${IMAGE} --machine sms --region ntsc-u --video-mode sms
    --frames 60 --hash
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc STREQUAL "0" OR NOT out MATCHES "(^|\n)frame 60 sha256 ([0-9a-f]+)\n")
  message(FATAL_ERROR "libretro.host.oracle: the runner's hash: exit ${rc}\n${out}${err}")
endif()
set(digest ${CMAKE_MATCH_2})
execute_process(COMMAND ${EMULATOR} ${HOST} ${MODULE} oracle ${IMAGE} 60 ${RAW} sms export ${digest}
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc STREQUAL "0")
  message(FATAL_ERROR "libretro.host.oracle: the oracle mode: exit ${rc}\n${out}${err}")
endif()
file(SIZE ${RAW} size)
if(NOT size EQUAL 147456)
  message(FATAL_ERROR "libretro.host.oracle: the raw picture is ${size} bytes, not 147456")
endif()
]=] NEWLINE_STYLE UNIX @ONLY)
    cogmaster_add_test(NAME libretro.host.oracle
      COMMAND ${CMAKE_COMMAND} -DRUN=$<TARGET_FILE:cogmaster-run>
        -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host> -DMODULE=$<TARGET_FILE:cogmaster_libretro>
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/boot_to_play.sms
        -DRAW=${PROJECT_BINARY_DIR}/tests/oracle.rgb -P ${oracle_script}
      LABELS libretro portable TIMEOUT 20)
    # Fault prevented: an oracle mode that passes whatever frame it delivers. The same run with a
    # digest of zeros must fail naming the frame digest.
    string(REPEAT "0" 64 oracle_zero)
    set(oracle_control_cmd ${CMAKE_CROSSCOMPILING_EMULATOR}
      $<TARGET_FILE:cogmaster-test-libretro-host> $<TARGET_FILE:cogmaster_libretro> oracle
      ${PROJECT_BINARY_DIR}/fixtures/boot_to_play.sms 60
      ${PROJECT_BINARY_DIR}/tests/oracle-control.rgb sms export ${oracle_zero})
    string(REPLACE ";" "$<SEMICOLON>" oracle_control_cmd "${oracle_control_cmd}")
    cogmaster_add_test(NAME libretro.host.oracle.control
      COMMAND ${CMAKE_COMMAND} "-DCMD=${oracle_control_cmd}" -DCODE=1 "-DREGEX=frame digest"
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 20)
    # Fault prevented: a text or multicolour field the in-process host delivers differently from the
    # runner and the closed-form oracle. Each profile plays the built image with the machine option
    # (Game Gear in Master System video mode) and hashes its own full field; the CASE reads the
    # expected digest from the oracle's output, so no digest is passed in from here.
    # Timeout: 10 s floor; the image is static from frame 17, provisional twice a measured run.
    foreach(legacy_variant IN ITEMS text multi)
      foreach(legacy_profile IN ITEMS sms1 sms2 gg_sms)
        cogmaster_add_test(NAME libretro.host.legacy_modes.${legacy_variant}.${legacy_profile}
          COMMAND ${CMAKE_COMMAND} -DCASE=legacy -DNAME=legacy_modes_${legacy_variant}
            -DVARIANT=${legacy_variant} -DPROFILE=${legacy_profile} -DFRAMES=20 -DRUNNER=1
            -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/legacy_modes_${legacy_variant}.sms
            -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
            -DORACLE=$<TARGET_FILE:cogmaster-test-legacy-fixture> -DRUN=$<TARGET_FILE:cogmaster-run>
            -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host> -DMODULE=$<TARGET_FILE:cogmaster_libretro>
            "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
            -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
          LABELS libretro portable TIMEOUT 10)
      endforeach()
    endforeach()
    # Fault prevented: a VDP timing page whose digest differs between the runner and the in-process
    # host, so the image is a property of one frontend rather than of the core. Both hash the same
    # 256x192 SMS field at frame 100, after the frame-30 seal.
    # Timeout: 20 s floor; provisional until measured.
    cogmaster_add_test(NAME libretro.host.vdp_timing.sms2.page0
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=vdp_timing_sms2
        -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/vdp_timing_sms2.sms
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=100 -DHOST_MACHINE=sms2
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 20)
    # Fault prevented: a second VDP timing page whose digest differs between the runner and the
    # in-process host, so the page-2 pin is a property of one frontend rather than of the core.
    # Both hash the same 256x192 SMS field at frame 400, after the frame-330 page flip.
    # Timeout: 20 s floor; provisional until measured.
    cogmaster_add_test(NAME libretro.host.vdp_timing.sms2.page1
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=vdp_timing_sms2
        -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/vdp_timing_sms2.sms
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=400 -DHOST_MACHINE=sms2
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 20)
    # Fault prevented: a VDP timing page whose digest differs between the runner and the
    # in-process host on the SMS1, the Japanese SMS or the Game Gear, so a profile's page pins
    # are a property of one frontend rather than of the core. Every profile hashes the 256x192
    # SMS field at frames 100 and 400, from no-input runs; the Japanese image's region-code-3
    # header makes the runner's explicit ntsc-j and the host's auto region agree, and the Game
    # Gear comparison uses SMS video mode on both sides.
    # Timeout: 20 s floor; provisional until measured.
    foreach(spec IN ITEMS "sms1|sms1|sms|ntsc-u|sms" "sms-jp|sms|sms|ntsc-j|sms"
        "gg|gg|sms|ntsc-u|gg")
      string(REPLACE "|" ";" spec "${spec}")
      list(GET spec 0 host_profile)
      list(GET spec 1 host_machine)
      list(GET spec 2 host_video)
      list(GET spec 3 host_region)
      set(host_rom vdp_timing_${host_profile})
      set(host_ext sms)
      if(host_profile STREQUAL "sms-jp")
        set(host_rom vdp_timing_jp)
      elseif(host_profile STREQUAL "gg")
        set(host_ext gg)
      endif()
      foreach(spec_page IN ITEMS page0:100 page1:400)
        string(REPLACE ":" ";" spec_page "${spec_page}")
        list(GET spec_page 0 host_page)
        list(GET spec_page 1 host_frames)
        cogmaster_add_test(NAME libretro.host.vdp_timing.${host_profile}.${host_page}
          COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=${host_rom}
            -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/${host_rom}.${host_ext}
            -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
            -DMACHINE=${host_machine} -DVIDEO=${host_video} -DREGION=${host_region}
            -DFRAMES=${host_frames} -DHOST_MACHINE=${host_machine}
            -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
            -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
            -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
          LABELS libretro portable TIMEOUT 20)
      endforeach()
    endforeach()
    # Fault prevented: a host frame that differs from the runner's menu frame, a
    # 4 MiB image truncated into the old buffer, and a state round-trip that
    # changes the picture. The host holds button 1 (pad bit 4) for the block-0
    # menu; its frame digest must equal the runner's, and a save, run, load and
    # run must restore the same digest. The load must also log the board line
    # `board megacart ram 32768`, export a 32768-byte SYSTEM_RAM with a non-NULL
    # pointer, and export an empty SAVE_RAM with NULL.
    # Timeout: 30 s floor; one 10-frame run plus a 20-frame state round-trip of
    # a 4 MiB image, provisional.
    cogmaster_add_test(NAME libretro.host.megacart_menu
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=megacart_4m
        -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/megacart_4m.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sc3000 -DVIDEO=sms -DREGION=ntsc-u
        -DFRAMES=${COGMASTER_MEGACART_MENU_FRAMES} -DHOST_MACHINE=sc3000 -DPAD=0x10
        -DBOARD=megacart -DRAM=32768 -DCHECK_RAM=1
        -DINPUT=${PROJECT_BINARY_DIR}/tests/megacart_menu_block0.input
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 30)
    # Fault prevented: a board that runs in the runner but not in the in-process host, or one
    # that loads as a different board, so one image is not one board and one hash in both hosts.
    # Each row probes the runner's board name, hashes the same frame at the same machine, and
    # requires the host's load to log that board and its cartridge RAM.
    # Timeout: 10 s floor; one 2 MiB load and eight frames.
    cogmaster_add_test(NAME libretro.host.board.multicart_2m
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=multicart_2m
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/multicart_2m.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sc3000 -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=8 -DHOST_MACHINE=sc3000
        -DBOARD=multicart -DRAM=32768
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: the Janggun board running in one host only, or loading as another board.
    # Timeout: 10 s floor; one 64 KiB load and eight frames.
    cogmaster_add_test(NAME libretro.host.board.janggun
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=janggun
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/janggun.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=8 -DHOST_MACHINE=sms2
        -DBOARD=janggun -DRAM=0
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: the Seojin board running in one host only, or loading as another board.
    # Timeout: 10 s floor; one 64 KiB load and eight frames.
    cogmaster_add_test(NAME libretro.host.board.seojin
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=seojin
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/seojin.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=8 -DHOST_MACHINE=sms2
        -DBOARD=seojin -DRAM=0
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: the 188-in-1 board running in one host only, or loading as another board,
    # and the adapter naming it anything but the runner's own `korean_188in1`.
    # Timeout: 10 s floor; one 128 KiB load and eight frames.
    cogmaster_add_test(NAME libretro.host.board.korean_188
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=korean_188
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/korean_188.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sms -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=8 -DHOST_MACHINE=sms2
        -DBOARD=korean_188in1 -DRAM=0
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: the Card Catcher running in one host only, or loading as another board.
    # Timeout: 10 s floor; one 64 KiB load and eight frames.
    cogmaster_add_test(NAME libretro.host.board.cardcatcher
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=cardcatcher
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/cardcatcher.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sg1000 -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=8 -DHOST_MACHINE=sg1000
        -DBOARD=cardcatcher -DRAM=0
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: BASIC Level 3 running in one host only, or loading as another board, and
    # its 32 KiB cartridge RAM not named.
    # Timeout: 10 s floor; one 32 KiB load and eight frames.
    cogmaster_add_test(NAME libretro.host.board.basic3
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=basic3
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/basic3.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sc3000 -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=8 -DHOST_MACHINE=sc3000
        -DBOARD=level3 -DRAM=32768
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: the Music Editor running in one host only, or loading as another board, and
    # its 8 KiB cartridge RAM not named.
    # Timeout: 10 s floor; one 32 KiB load and eight frames.
    cogmaster_add_test(NAME libretro.host.board.music_editor
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=music_editor
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/music_editor.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sc3000 -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=8 -DHOST_MACHINE=sc3000
        -DBOARD=music_editor -DRAM=8192
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
    # Fault prevented: the Terebi Oekaki running in one host only, or loading as another board.
    # Timeout: 20 s floor; one 8 KiB load and ten frames.
    cogmaster_add_test(NAME libretro.host.board.terebi
      COMMAND ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=terebi
        -DIMAGE=${COGMASTER_FIXTURES_DIR}/terebi.bin
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DMACHINE=sg1000 -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=10 -DHOST_MACHINE=sg1000
        -DBOARD=terebi -DRAM=0
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 20)
    # Fault prevented: a board assertion that can never fail. The Terebi row with a deliberately
    # wrong board name in the host argument must fail naming the failed CHECK, while the probe
    # still asserts the real board.
    # Timeout: 20 s floor; the same load and ten frames, expected to fail.
    string(REPLACE ";" "\;" board_wrong_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
    set(board_wrong_cmd ${CMAKE_COMMAND} -DCASE=host_frame -DNAME=terebi
      -DIMAGE=${COGMASTER_FIXTURES_DIR}/terebi.bin
      -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
      -DMACHINE=sg1000 -DVIDEO=sms -DREGION=ntsc-u -DFRAMES=10 -DHOST_MACHINE=sg1000
      -DBOARD=terebi -DRAM=0 -DWRONG_BOARD=megacart
      -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
      -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${board_wrong_emulator}"
      -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake)
    string(REPLACE ";" "$<SEMICOLON>" board_wrong_cmd "${board_wrong_cmd}")
    cogmaster_add_test(NAME libretro.host.board.terebi.self_test
      COMMAND ${CMAKE_COMMAND} "-DCMD=${board_wrong_cmd}" -DCODE=1 "-DREGEX=CHECK"
        -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake
      LABELS libretro portable TIMEOUT 20)
    set_tests_properties(libretro.host.board.terebi.self_test
      PROPERTIES DEPENDS libretro.host.board.terebi)
    # Fault prevented: an adapter that drops a typed code, applies it to the
    # wrong picture, keeps it after it is disabled, accepts a decodable code the
    # core cannot patch instead of dropping it, does not accept both the nine-
    # and six-digit forms, or lets a refused load drop the player's codes
    # silently, so retro_cheat_set is a published entry point that changes
    # nothing. The adapter and the library cannot drift on the add-refusal word:
    # the one refusal reachable through the rebuild is pinned to the fixed
    # `cheat range`, its SG-profile case proved through the exported work-RAM
    # size, while the two distinguishable tokens stay future-proofing. The
    # Pro Action Replay sub-case fails when an eight-digit code never reaches the
    # table, its picture does not change, a disable does not return the baseline,
    # or a state load loses the patch. The X-Terminator sub-case fails when a
    # prefixed code never reaches the table, a kind is flattened to Pro Action
    # Replay (the di fixture would then write where the prefixed form must write
    # nothing), a disable does not return the sentinel, or the exported byte at
    # the code address is not the code's data. The picture and state-load proofs
    # for this kind live in the core tests; this host case proves the delivery.
    # The third fixture is the
    # interrupt-write image whose handler reads the code address at $0038.
    # Timeout: 60 s floor; provisional until measured.
    cogmaster_add_test(NAME libretro.cheat.set
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> cheat
        ${PROJECT_BINARY_DIR}/fixtures/cheat_compare.sms
        ${COGMASTER_CHEAT_BASELINE_SHA256} ${COGMASTER_CHEAT_ON_SHA256}
        ${PROJECT_BINARY_DIR}/fixtures/cheat_ram.sms
        ${COGMASTER_CHEAT_RAM_BASELINE_SHA256} ${COGMASTER_CHEAT_RAM_ON_SHA256}
        ${PROJECT_BINARY_DIR}/fixtures/cheat_xt.sms
      LABELS libretro portable TIMEOUT 60)
    # Fault prevented: a refused load that quietly keeps the code, one that
    # silently loses it, a host-layer edge left to chance, and a fixed word
    # that echoes the typed string.
    # Timeout: 60 s floor; provisional until measured.
    cogmaster_add_test(NAME libretro.cheat.failed_load
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> cheat_failed_load
        ${PROJECT_BINARY_DIR}/fixtures/cheat_compare.sms
        ${COGMASTER_CHEAT_BASELINE_SHA256} ${COGMASTER_CHEAT_ON_SHA256}
      LABELS libretro portable TIMEOUT 60)
    # Fault prevented: a frontend user locked out by a BIOS that is merely present (a header-failing game
    # would lock up), a failed load where a warning and a working fast boot would do, a path or a file name
    # read from anywhere but the one system folder, a Game Gear cartridge sent to a BIOS, and a region that
    # opens another region's file. The file names come from the built .info.
    # Timeout: 20 s floor; 2 x 1.68 s (be32), slowest of 8 runs, run 43074158512.
    string(REPLACE ";" "$<SEMICOLON>" bios_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
    cogmaster_add_test(NAME libretro.host.bios
      COMMAND ${CMAKE_COMMAND} -DCASE=bios -DINFO=${PROJECT_BINARY_DIR}/libretro/cogmaster_libretro.info
        -DCART=${COGMASTER_FIXTURES_DIR}/bios_probe.sms -DGG_CART=${COGMASTER_FIXTURES_DIR}/boot_to_play.gg
        -DBIOS=${COGMASTER_FIXTURES_DIR}/bios_shape.bin -DOUT=${PROJECT_BINARY_DIR}/tests/libretro-bios
        -DNOCART=${COGMASTER_FIXTURES_DIR}/bios_nocart.bin
        -DPAGED128=${COGMASTER_FIXTURES_DIR}/bios_paged_128.bin
        -DPAGED256=${COGMASTER_FIXTURES_DIR}/bios_paged_256.bin
        -DBIOS_GG=${COGMASTER_FIXTURES_DIR}/bios_gg.bin
        -DGG_CART_BIOS=${COGMASTER_FIXTURES_DIR}/bios_gg_cart.gg
        -DSG_IMAGE=${COGMASTER_FIXTURES_DIR}/sg_modes_g1.sg
        -DTESTCARD_SMS=${COGMASTER_TESTCARD_SHA256_SMS}
        -DTESTCARD_GG=${COGMASTER_TESTCARD_SHA256_GG}
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${bios_emulator}"
        -P ${CMAKE_CURRENT_LIST_FILE}
      LABELS libretro portable TIMEOUT 20)
    # Fault prevented: a Sports Pad or Paddle title that gets the wrong device, an unbounded motion sum or motion that never reaches
    # the guest, or a non-3-D title held on a picture that never arrives; a Light Phaser pointer
    # mapped without the crop, a crosshair drawn into a hashed or persistent buffer, or a Pause that
    # a gun on port 0 loses.
    foreach(adapter_case IN ITEMS devices.options devices.sources devices.clamp devices.motion
        stereo.alternate stereo.one_eye)
      string(REGEX REPLACE "^[a-z]+\\." "" adapter_name "${adapter_case}")
      # Timeout: 60 s; 2 x 15.76 s, slowest of 1 run, run 42978311844 (be32 lane).
      cogmaster_add_test(NAME libretro.host.${adapter_case}
        COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> adapter ${adapter_name}
          ${PROJECT_BINARY_DIR}/fixtures
        LABELS libretro portable TIMEOUT 60)
    endforeach()
    foreach(adapter_case IN ITEMS gun.aim gun.cursor gun.crosshair)
      string(REGEX REPLACE "^[a-z]+\\." "" adapter_name "${adapter_case}")
      # Timeout: 10 s floor; 2 x 1.72 s (gun.crosshair on be32), slowest of 8 runs, run 43015673654.
      cogmaster_add_test(NAME libretro.host.${adapter_case}
        COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> adapter ${adapter_name}
          ${PROJECT_BINARY_DIR}/fixtures
        LABELS libretro portable TIMEOUT 10)
    endforeach()
    # Fault prevented: the FM option attaching, detaching or refusing the unit differently from the
    # library's setting, or failing the load of Game Gear content.
    cogmaster_add_test(NAME libretro.host.fm_option
      COMMAND ${CMAKE_COMMAND} -DCASE=fm_option -DNAME=fm_sweep
        -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/fm_sweep.sms
        -DGG_IMAGE=${PROJECT_BINARY_DIR}/fixtures/psg_sweep.gg
        -DEXPECTED=${PROJECT_SOURCE_DIR}/tests/built/expected.txt
        -DRUN=$<TARGET_FILE:cogmaster-run> -DHOST=$<TARGET_FILE:cogmaster-test-libretro-host>
        -DMODULE=$<TARGET_FILE:cogmaster_libretro> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P ${PROJECT_SOURCE_DIR}/tests/fixtures/tests.cmake
      LABELS libretro portable TIMEOUT 10)
  endif()
  # Fault prevented: the core RetroArch loads shows a frame, rate, geometry
  # or audio length other than the library's, or needs content to start.
  # The arguments are the pinned hash, the crop and the display aspect.
  cogmaster_add_test(NAME libretro.host.xrgb8888
    COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> xrgb8888
      ${COGMASTER_TESTCARD_SHA256_SMS} 256 192 32 21
    LABELS libretro portable TIMEOUT 60)
  cogmaster_add_test(NAME libretro.host.rgb565
    COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro_rgb565> rgb565
      ${COGMASTER_TESTCARD_SHA256_SMS} 256 192 32 21
    LABELS libretro portable TIMEOUT 60)
  # The Game Gear crop, 160 x 144 at a 6:5 pixel, shows at 4:3.
  cogmaster_add_test(NAME libretro.host.gg
    COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro_gg> xrgb8888
      ${COGMASTER_TESTCARD_SHA256_GG} 160 144 4 3
    LABELS libretro portable TIMEOUT 60)

  # Fault prevented: a size that changes after load, after a frame, after an
  # unserialize or after a reset, a tail that survives a save, or a continuation
  # that diverges on a second module.
  # Timeout: 60 s; 2 x 1.00 s (be32, roundtrip.rgb565), slowest of 8 runs, run 48502420947.
  foreach(state_case IN ITEMS "roundtrip|xrgb8888|cogmaster_libretro"
      "roundtrip.rgb565|rgb565|cogmaster_libretro_rgb565"
      "roundtrip.gg|xrgb8888|cogmaster_libretro_gg")
    string(REPLACE "|" ";" state_case "${state_case}")
    list(GET state_case 0 state_name)
    list(GET state_case 1 state_format)
    list(GET state_case 2 state_module)
    cogmaster_add_test(NAME libretro.state.${state_name}
      COMMAND cogmaster-test-libretro-host $<TARGET_FILE:${state_module}> state roundtrip ${state_format}
      LABELS libretro portable TIMEOUT 60)
  endforeach()

  # Fault prevented: an unserialize that resets the 3-D hysteresis or the Light
  # Phaser cursor, so run-ahead teleports the picture.
  # Timeout: 60 s; 2 x 0.52 s (be32), slowest of 8 runs, run 48502420947.
  cogmaster_add_test(NAME libretro.state.presentation
    COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> state presentation xrgb8888
    LABELS libretro portable TIMEOUT 60)

  # Fault prevented: an achievements host holding a stale or wrong-size RAM
  # pointer, or a host write that does not survive a state round trip.
  # Timeout: 60 s; 2 x 0.05 s (be32), slowest of 8 runs, run 48502420947.
  cogmaster_add_test(NAME libretro.state.system_ram
    COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> state system_ram xrgb8888
    LABELS libretro portable TIMEOUT 60)

  # Fault prevented: an adapter whose save, speculative run, restore, shown-run
  # order changes the shown picture or PCM, so run-ahead teleports the picture,
  # and a .info that claims deterministic with no test behind the claim.
  # Timeout: 60 s; 2 x 1.49 s (be32), slowest of 8 runs, run 48529907274.
  cogmaster_add_test(NAME libretro.state.runahead
    COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> state runahead xrgb8888
    LABELS libretro portable TIMEOUT 60)

  # Fault prevented: a player's older state refused by the core after an update, or an old state
  # taken during rollback netplay, so the two sides play different revisions.
  # tests/core/tests.cmake unpacks the states.
  if(COGMASTER_FIXTURES)
    foreach(older IN ITEMS "sms|vdp_lines_240.sms|format20-r30-lines240-sms"
        "gg|boot_to_play.gg|format20-r30-boot-to-play-gg")
      string(REPLACE "|" ";" older "${older}")
      list(GET older 0 name)
      list(GET older 1 image)
      list(GET older 2 state)
      # Timeout: 60 s; new test, no runs yet.
      cogmaster_add_test(NAME libretro.state.older_${name}
        COMMAND cogmaster-test-libretro-host $<TARGET_FILE:cogmaster_libretro> state older
          ${PROJECT_BINARY_DIR}/fixtures/${image} ${COGMASTER_OLD_STATES_DIR}/${state}.dat
        LABELS libretro portable TIMEOUT 60)
    endforeach()
  endif()


  # The .info claims only what a test proves.
  set(libretro_inventory ${PROJECT_SOURCE_DIR}/tests/inventory/${COGMASTER_INVENTORY}.txt)
  # Fault prevented: RetroArch turns on a feature the .info claims and no
  # test exercises.
  cogmaster_add_test(NAME libretro.info_claims
    COMMAND ${CMAKE_COMMAND} -DINFO=${PROJECT_BINARY_DIR}/libretro/cogmaster_libretro.info
      -DINVENTORY=${libretro_inventory} -DCHECK=info_claims -P ${libretro_scripts}/repository.cmake
    LABELS libretro TIMEOUT 10)
  # Fault prevented: a claims check that passes whatever the .info says. A
  # .info whose "true" claim maps to no test must fail, naming that claim.
  set(libretro_fixture ${PROJECT_BINARY_DIR}/libretro/unmapped_claim.info)
  file(WRITE ${libretro_fixture} "supports_no_game = \"true\"\nsavestate_features = \"unclaimed\"\n")
  set(libretro_cmd ${CMAKE_COMMAND} -DINFO=${libretro_fixture}
    -DINVENTORY=${libretro_inventory} -DCHECK=info_claims -P ${libretro_scripts}/repository.cmake)
  string(REPLACE ";" "$<SEMICOLON>" libretro_cmd "${libretro_cmd}")
  cogmaster_add_test(NAME libretro.info_claims.self_test
    COMMAND ${CMAKE_COMMAND} "-DCMD=${libretro_cmd}" -DCODE=1
      "-DREGEX=savestate_features = .unclaimed. maps to no test" -P ${libretro_scripts}/expect_fail.cmake
    LABELS libretro TIMEOUT 10)
  # Fault prevented: a multi-token savestate_features value where only the
  # first token is backed. An unmapped second token must fail, naming the line.
  set(libretro_tokens_fixture ${PROJECT_BINARY_DIR}/libretro/unmapped_token.info)
  file(WRITE ${libretro_tokens_fixture}
    "supports_no_game = \"true\"\nsavestate_features = \"deterministic,unclaimed\"\n")
  set(libretro_cmd ${CMAKE_COMMAND} -DINFO=${libretro_tokens_fixture}
    -DINVENTORY=${libretro_inventory} -DCHECK=info_claims -P ${libretro_scripts}/repository.cmake)
  string(REPLACE ";" "$<SEMICOLON>" libretro_cmd "${libretro_cmd}")
  cogmaster_add_test(NAME libretro.info_claims.self_test.tokens
    COMMAND ${CMAKE_COMMAND} "-DCMD=${libretro_cmd}" -DCODE=1
      "-DREGEX=savestate_features = .deterministic,unclaimed. maps to no test"
      -P ${libretro_scripts}/expect_fail.cmake
    LABELS libretro TIMEOUT 10)
  # Fault prevented: a firmware row in the .info that no test backs. A built .info claiming
  # firmware0_opt against an inventory without libretro.host.bios must fail naming the claim.
  set(libretro_firmware_info ${PROJECT_BINARY_DIR}/libretro/firmware_claim.info)
  set(libretro_firmware_inventory ${PROJECT_BINARY_DIR}/libretro/firmware_inventory.txt)
  file(CONFIGURE OUTPUT ${libretro_firmware_info} CONTENT "firmware0_opt = \"true\"\n"
    NEWLINE_STYLE UNIX @ONLY)
  file(CONFIGURE OUTPUT ${libretro_firmware_inventory} CONTENT "libretro.host.content\tlibretro,portable\n"
    NEWLINE_STYLE UNIX @ONLY)
  set(libretro_cmd ${CMAKE_COMMAND} -DINFO=${libretro_firmware_info}
    -DINVENTORY=${libretro_firmware_inventory} -DCHECK=info_claims -P ${libretro_scripts}/repository.cmake)
  string(REPLACE ";" "$<SEMICOLON>" libretro_cmd "${libretro_cmd}")
  # Timeout: 20 s floor; 2 x 0.27 s (windows-arm64), slowest of 7 runs, run 43074158512.
  cogmaster_add_test(NAME libretro.info_claims.self_test.firmware
    COMMAND ${CMAKE_COMMAND} "-DCMD=${libretro_cmd}" -DCODE=1
      "-DREGEX=firmware_opt needs libretro.host.bios" -P ${libretro_scripts}/expect_fail.cmake
    LABELS libretro TIMEOUT 20)
endif()
