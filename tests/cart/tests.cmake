# cogmaster_probe through the public header alone, over synthetic images.
add_executable(cogmaster-test-cartdb ${CMAKE_CURRENT_LIST_DIR}/test_cartdb.c)
target_link_libraries(cogmaster-test-cartdb PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-cartdb)
cogmaster_add_test(NAME cart.database COMMAND cogmaster-test-cartdb LABELS cart portable TIMEOUT 10)
cogmaster_add_test(NAME cart.fixture_identity COMMAND cogmaster-test-cartdb
  ${PROJECT_BINARY_DIR}/fixtures/battery.sms LABELS cart portable TIMEOUT 10)
target_include_directories(cogmaster-test-cartdb PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_executable(cogmaster-cartdb ${PROJECT_SOURCE_DIR}/tools/cartdb.c ${PROJECT_SOURCE_DIR}/src/sha1.c)
cogmaster_warnings(cogmaster-cartdb)
target_include_directories(cogmaster-cartdb PRIVATE ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/generated)
string(REPLACE ";" "$<SEMICOLON>" cartdb_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
# Fault prevented: filename classification and a changed assembler output losing battery metadata.
cogmaster_add_test(NAME cart.fixture_hash COMMAND ${CMAKE_COMMAND}
  -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/battery.sms
  -DFACT=${CMAKE_CURRENT_LIST_DIR}/fixture_facts.txt
  -DOUT=${PROJECT_BINARY_DIR}/tests/cart-fixture -DORACLE=$<TARGET_FILE:cogmaster-test-cartdb>
  "-DEMULATOR=${cartdb_emulator}" -P ${CMAKE_CURRENT_LIST_DIR}/fixture.cmake
  LABELS cart portable TIMEOUT 10)
set(cmd ${CMAKE_COMMAND} -DWRONG=1 -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/battery.sms
  -DFACT=${CMAKE_CURRENT_LIST_DIR}/fixture_facts.txt -P ${CMAKE_CURRENT_LIST_DIR}/fixture.cmake)
string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
cogmaster_add_test(NAME cart.fixture_wrong_hash COMMAND ${CMAKE_COMMAND}
  "-DCMD=${cmd}" -DCODE=1 "-DREGEX=SHA-1.*mismatch"
  -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake LABELS cart portable TIMEOUT 10)
# Fault prevented: an owned image edited without its table row, so the default controller or region no
# longer applies and nothing notices. A wrong declared hash for each image must fail the same check.
# Timeout: 10 s floor; 2 x 0.08 s, slowest of 1 run, run 42978311844.
foreach(row IN ITEMS 3:sports:sports_pad 4:paddle:paddle)
  string(REPLACE ":" ";" row "${row}")
  list(GET row 0 index)
  list(GET row 1 case)
  list(GET row 2 image)
  set(identity ${CMAKE_COMMAND} -DHASH_ONLY=1 -DROW=${index}
    -DIMAGE=${PROJECT_BINARY_DIR}/fixtures/${image}.sms
    -DFACT=${CMAKE_CURRENT_LIST_DIR}/fixture_facts.txt)
  cogmaster_add_test(NAME cart.fixture_identity.${case} COMMAND ${identity}
    -P ${CMAKE_CURRENT_LIST_DIR}/fixture.cmake LABELS cart portable TIMEOUT 10)
  set(cmd ${identity} -DWRONG=1 -P ${CMAKE_CURRENT_LIST_DIR}/fixture.cmake)
  string(REPLACE ";" "$<SEMICOLON>" cmd "${cmd}")
  cogmaster_add_test(NAME cart.fixture_wrong_hash.${case} COMMAND ${CMAKE_COMMAND}
    "-DCMD=${cmd}" -DCODE=1 "-DREGEX=SHA-1.*mismatch"
    -P ${PROJECT_SOURCE_DIR}/tests/cmake/expect_fail.cmake LABELS cart portable TIMEOUT 10)
endforeach()
# Fault prevented: guessed whole-image identities, conflicting facts and metadata parser drift.
cogmaster_add_test(NAME cart.generator COMMAND ${CMAKE_COMMAND}
  -DGEN=$<TARGET_FILE:cogmaster-cartdb> -DOUT=${PROJECT_BINARY_DIR}/tests/cartdb
  -DFACT=${CMAKE_CURRENT_LIST_DIR}/fixture_facts.txt
  -DPINS=${PROJECT_SOURCE_DIR}/pins.txt -DTABLE=${PROJECT_SOURCE_DIR}/src/cartdb.inc
  "-DEMULATOR=${cartdb_emulator}" -P ${CMAKE_CURRENT_LIST_DIR}/generator.cmake
  LABELS cart portable TIMEOUT 10)
# Fault prevented: a ledger identity, status or reason computed anywhere but the generator, a hostile
# title reaching a ledger, a page or a spreadsheet, and a count that is only a claim. Host only: the
# slow lanes run cart.generator, which proves the compound identity against a typed literal.
# Timeout: 60 s floor; 2 x 0.38 s (windows-arm64), slowest of 2 runs, run 43153144670.
cogmaster_add_test(NAME cart.generator.catalog COMMAND ${CMAKE_COMMAND}
  -DGEN=$<TARGET_FILE:cogmaster-cartdb> -DOUT=${PROJECT_BINARY_DIR}/tests/cartdb-catalog
  "-DEMULATOR=${cartdb_emulator}" -P ${CMAKE_CURRENT_LIST_DIR}/catalog.cmake
  LABELS cart TIMEOUT 60)
add_executable(cogmaster-test-cart ${CMAKE_CURRENT_LIST_DIR}/test_cart.c)
target_link_libraries(cogmaster-test-cart PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-cart PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-cart)

# Fault prevented: an image guessed onto the wrong board, a header read from
# the wrong place or past the image, a Sega game turned Korean by data bytes
# that merely look like register stores, or a probe whose answer depends on
# anything but the bytes, so a host's probe and the load disagree.
foreach(case IN ITEMS probe.branches probe.pure probe.scan probe.sizes)
  # Timeout: 10 s floor; 2 x 0.18 s, slowest of 2 runs, run 39376644025, provisional.
  cogmaster_add_test(NAME cart.${case} COMMAND cogmaster-test-cart ${case}
    LABELS cart portable TIMEOUT 10)
endforeach()

# The controller a dump defaults to, the region a paddle dump gets and the default a profile cannot
# take, over every row of the table against the codes and the availability rule written out again.
add_executable(cogmaster-test-cart-device ${CMAKE_CURRENT_LIST_DIR}/test_cart_device.c)
target_include_directories(cogmaster-test-cart-device PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-cart-device PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-cart-device PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-cart-device)

# Fault prevented: a Paddle dump that loads as export and finds no paddle, or a default the profile
# cannot take that fails the load instead of degrading to a pad.
foreach(case IN ITEMS defaults region degrade none)
  # Timeout: 20 s floor; 2 x 0.05 s, slowest of 1 run, run 42973268415.
  cogmaster_add_test(NAME cart.device.${case} COMMAND cogmaster-test-cart-device ${case}
    LABELS cart portable TIMEOUT 20)
endforeach()

# The Korean Janggun board, identified by its $6000 store sites: a constructed 512 KiB body loads
# on the SMS, its four registers page slots 2 to 5, power-on shows banks 0 to 5, bit 6 of a bank
# byte is not wired and bit 7 reads every byte bit-reversed.
add_executable(cogmaster-test-janggun ${CMAKE_CURRENT_LIST_DIR}/test_janggun.c)
target_include_directories(cogmaster-test-janggun PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-janggun PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-janggun)
# Fault prevented: a $6000/$A000/$8000/$4000 register that pages the wrong slot, a power-on bank
# other than 0 to 5, bit 6 moving the bank, bit 7 not reversing every byte, or a bank byte reading
# past the padded image.
# Timeout: 30 s floor; the body is 512 KiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.janggun.load COMMAND cogmaster-test-janggun load
  LABELS cart portable TIMEOUT 30)

# The Korean Seo Jin board: a 512 KiB body of sixteen 32 KiB games whose first 1 KiB carries the
# game number, probed to board 13 by three ordinary $FFF0 store sites. The $FFF0 game select folds
# into the bank number, the first 1 KiB comes from the selected game, the $FFFD-$FFFF registers
# page 16 KiB banks, and every read has bit 7 inverted.
add_executable(cogmaster-test-seojin ${CMAKE_CURRENT_LIST_DIR}/test_seojin.c)
target_include_directories(cogmaster-test-seojin PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-seojin PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-seojin)
# Fault prevented: a $FFF0 game select that does not reach the mapper or is not masked to four
# bits, a first 1 KiB that does not follow the game, a bank fold that drops the game number, or a
# read without bit 7 inverted.
# Timeout: 30 s floor; the body is 512 KiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.seojin.load COMMAND cogmaster-test-seojin load
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a disabled cartridge's board taking the $FFFD-$FFFF writes that page a full-size
# BIOS or latching its $FFF0 game select, or an enabled or Game Gear board that stops latching.
# Timeout: 30 s floor; the body is 512 KiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.seojin.disabled COMMAND cogmaster-test-seojin disabled
  LABELS cart portable TIMEOUT 30)
# Fault prevented: the strict load taking a state of the revision before the board's decode moved,
# a refused load that changes the instance, or an older load that refuses or loses the game select.
# Timeout: 30 s floor; the body is 512 KiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.seojin.older_state COMMAND cogmaster-test-seojin older_state
  LABELS cart portable TIMEOUT 30)

# The Korean 188-in-1 board, identified by its $2000-$3FFF store sites: a constructed 1 MiB body
# loads on the SMS, one base register pages the four windows above $4000 from the shared formula
# (the base exclusive-or $1F reduced modulo twice the page count), and $0000-$3FFF stay static.
add_executable(cogmaster-test-korean-188 ${CMAKE_CURRENT_LIST_DIR}/test_korean_188.c)
target_include_directories(cogmaster-test-korean-188 PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-korean-188 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-korean-188)
# Fault prevented: a $2000-$3FFF base write that pages the wrong bank, an exclusive-or other than
# $1F, four windows that are not consecutive, a $0000-$3FFF window that moves, or a register value
# that reads past the padded image.
# Timeout: 30 s floor; the body is 1 MiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.korean_188.load COMMAND cogmaster-test-korean-188 load
  LABELS cart portable TIMEOUT 30)

# The SC-3000's 4 MiB Megacart, identified by its exact body size: the board loads with its own
# 32 KiB of cartridge RAM, its power-on reset selects block 127, a soft reset holds the latch, and
# the catalogue's 4 MiB digest names the same board.
add_executable(cogmaster-test-megacart ${CMAKE_CURRENT_LIST_DIR}/test_megacart.c)
target_include_directories(cogmaster-test-megacart PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-megacart PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-megacart)
# Fault prevented: a 4 MiB body run flat as a ROM-only image, a power-on that does not select block
# 127, a soft reset that clears a latch with no reset line, and a catalogue row naming another board
# for the 4 MiB digest.
# Timeout: 30 s floor; the body is 4 MiB, so the SHA-1, the copy and the CRC-32 are linear over it.
cogmaster_add_test(NAME cart.megacart.load COMMAND cogmaster-test-megacart load
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a $E0-$FF latch write that records a fault or counts as an unmapped write, a
# memory write to $00E0 that latches a block, a $DF write that latches instead of reaching the PPI,
# or a profile without the latch latching one.
cogmaster_add_test(NAME cart.megacart.latch COMMAND cogmaster-test-megacart latch
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a length rounded to 4 MiB or 2 MiB, a size at the exact boundary accepted on the
# wrong side, a 4 MiB body loaded on a profile that is not the SC-3000, and a refused load that
# allocates the cartridge buffer anyway.
cogmaster_add_test(NAME cart.megacart.refusals COMMAND cogmaster-test-megacart refusals
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a power reset that does not select block 127, a soft reset that clears a latch
# with no reset line, or a saved latch refused on load.
cogmaster_add_test(NAME cart.megacart.reset COMMAND cogmaster-test-megacart reset
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a latch, a RAM byte or a state size that does not round-trip, or a Megacart state
# accepted on a plain SC-3000.
cogmaster_add_test(NAME cart.megacart.state COMMAND cogmaster-test-megacart state
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a latch value selecting a block other than the stamp names (D5 unused, D6 the
# A20 bit, D7 the EPROM half), a window reading past the image, or $8000-$FFFF answering ROM.
cogmaster_add_test(NAME cart.megacart.window COMMAND cogmaster-test-megacart window
  LABELS cart portable TIMEOUT 30)

# The 4 MiB Megacart loader's bounds, over a generated buffer: a truncated,
# oversized, wrongly sized or wrong-profile body is refused without changing the
# instance or the allocator, and a jammed 4 MiB body returns inside the frame
# bound.
add_executable(cogmaster-test-megacart-load ${CMAKE_CURRENT_LIST_DIR}/test_megacart_load.c)
target_include_directories(cogmaster-test-megacart-load PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-megacart-load PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-megacart-load)
# Fault prevented: a 4 MiB body that is not exactly 4 MiB loading, the copier strip applying at any
# page offset, a refused load that allocates or changes the instance, a 4 MiB body loading on a
# profile that is not the SC-3000, a signed body (block 0 carrying a Castle signature) loading on a
# non-SC-3000 profile, or a jammed 4 MiB guest holding a frame past its deadline.
# Timeout: 30 s floor; the body is 4 MiB, so the hash, the copy and the frame are linear over it.
cogmaster_add_test(NAME cart.megacart.limits COMMAND cogmaster-test-megacart-load limits
  LABELS cart portable TIMEOUT 30)

# The SC-3000's 2 MiB MkII Multicart, identified by its exact body size: the board loads with its
# own 32 KiB of cartridge RAM, its power-on reset selects block 63, a soft reset holds the latch,
# D7 is a latch enable rather than an address bit, and the 32 KiB window's two halves are not
# mirrors.
add_executable(cogmaster-test-multicart ${CMAKE_CURRENT_LIST_DIR}/test_multicart.c)
target_include_directories(cogmaster-test-multicart PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-multicart PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-multicart)
# Fault prevented: a 2 MiB body run flat as a ROM-only image, a power-on that does not select block
# 63, a soft reset that clears a latch with no reset line, or a probe that names another board.
# Timeout: 30 s floor; the body is 2 MiB, so the SHA-1, the copy and the CRC-32 are linear over it.
cogmaster_add_test(NAME cart.multicart.load COMMAND cogmaster-test-multicart load
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a D7 that acts as an address bit instead of the latch enable, a D5 that moves the
# block, a D6 that does not add 32, or a latch value selecting a block other than the stamp names.
# Timeout: 30 s floor; the body is 2 MiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.multicart.latch COMMAND cogmaster-test-multicart latch
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a 32 KiB window whose two halves are mirrors (the console's own 2 KiB), a $C800
# write reaching $C000, $8000 answering ROM instead of the board's RAM, or a full round-trip that
# does not match the accessor's buffer.
# Timeout: 30 s floor; the body is 2 MiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.multicart.window COMMAND cogmaster-test-multicart window
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a latch or a RAM byte that does not round-trip through a saved state, or a state
# size other than the pinned 320,228 bytes.
# Timeout: 30 s floor; the body is 2 MiB, so the probe hash is linear over it.
cogmaster_add_test(NAME cart.multicart.state COMMAND cogmaster-test-multicart state
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a length rounded to 2 MiB, a size at the exact boundary accepted on the wrong
# side, the copier strip applying at the wrong offset, a 2 MiB body loaded on a profile that is not
# the SC-3000, a NULL image or a zero-length body accepted, or a refused load that allocates.
# Timeout: 30 s floor; the body is 2 MiB, so the probe hash and the copy are linear over it.
cogmaster_add_test(NAME cart.multicart.refusals COMMAND cogmaster-test-multicart refusals
  LABELS cart portable TIMEOUT 30)
# Fault prevented: a jammed 2 MiB guest holding a frame past its deadline.
# Timeout: 30 s floor; the body is 2 MiB, so the hash, the copy and the frame are linear over it.
cogmaster_add_test(NAME cart.multicart.limits COMMAND cogmaster-test-multicart limits
  LABELS cart portable TIMEOUT 30)

# Fault prevented: a sourced SG-1000 board selected by the wrong path (a registered image probed
# instead of taken from its row, or an unregistered one missed by the scan), a window that reads
# back the wrong byte or mirror, and a tie image that loads instead of being refused.
add_executable(cogmaster-test-sg-board ${CMAKE_CURRENT_LIST_DIR}/test_sg_board.c)
target_include_directories(cogmaster-test-sg-board PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-sg-board PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-sg-board)
cogmaster_add_test(NAME cart.sg_board COMMAND cogmaster-test-sg-board ${PROJECT_BINARY_DIR}/fixtures
  LABELS cart portable TIMEOUT 10)

# The SG-1000 Card Catcher: a 64 KiB owned image whose SHA-1 is its fixture fact probes as board 16
# and loads on the SG-1000 and the Master System 2. $0000-$7FFF reads the card and $8000-$BFFF reads
# $FF; there is no register; $C000-$FFFF stays the console's work RAM; and a 48 KiB slice of the
# same bytes probes ROM_ONLY and answers the image at $8000, so the $FF window is a real difference.
add_executable(cogmaster-test-cardcatcher ${CMAKE_CURRENT_LIST_DIR}/test_cardcatcher.c)
target_include_directories(cogmaster-test-cardcatcher PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-cardcatcher PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-cardcatcher)
# Fault prevented: a board run flat as ROM-only, a $8000-$BFFF window that answers the image, a
# register that latches a write, a work-RAM shadow, or a state size that carries RAM the board does
# not map.
# Timeout: 10 s floor; the body is 64 KiB and the program finishes inside the first frame.
cogmaster_add_test(NAME cart.cardcatcher.map
  COMMAND cogmaster-test-cardcatcher ${PROJECT_BINARY_DIR}/fixtures/cardcatcher.bin map
  LABELS cart portable TIMEOUT 10)
# Fault prevented: a state that carries board RAM or a card window that does not round-trip, or a
# state size other than the SG-1000 base.
# Timeout: 10 s floor; the body is 64 KiB and the state is the SG-1000 base.
cogmaster_add_test(NAME cart.cardcatcher.state
  COMMAND cogmaster-test-cardcatcher ${PROJECT_BINARY_DIR}/fixtures/cardcatcher.bin state
  LABELS cart portable TIMEOUT 10)

# The SC-3000 BASIC Level 3 cartridge: a 32 KiB headerless body carrying the 29 signature bytes at
# $6A20 probes as board 17 with its own 32 KiB of cartridge RAM answering $8000-$FFFF, the lower
# 16 KiB through the cartridge path and the upper 16 KiB in place of the console's 2 KiB.
add_executable(cogmaster-test-basic3 ${CMAKE_CURRENT_LIST_DIR}/test_basic3.c)
target_include_directories(cogmaster-test-basic3 PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-basic3 PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-basic3)
# Fault prevented: a signature that names the wrong board or machine, a 32 KiB window that stops
# before $FFFF or answers ROM, an accessor that returns the console's 2 KiB, or a state size that
# omits the board's RAM.
# Timeout: 10 s floor; the body is 32 KiB, so the probe hash and the copy are linear over it.
foreach(case IN ITEMS map window state)
  cogmaster_add_test(NAME cart.basic3.${case} COMMAND cogmaster-test-basic3 ${case}
    LABELS cart portable TIMEOUT 10)
endforeach()

# The SC-3000 Music Editor: a 32 KiB headerless body carrying "PIANO" at $0841 probes as board 18
# with 8 KiB of read/write RAM at $8000-$9FFF, a modulo ROM mirror at $A000-$BFFF, and the
# console's own 2 KiB at $C000-$FFFF, because the 2 KiB MAME places at $C000-$C3FF is deliberately
# not installed.
add_executable(cogmaster-test-music_editor ${CMAKE_CURRENT_LIST_DIR}/test_music_editor.c)
target_include_directories(cogmaster-test-music_editor PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-music_editor PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-music_editor)
# Fault prevented: a window that reaches $A000-$BFFF or masks by the console's 2 KiB, a ROM arm
# that answers $FF instead of mirroring, a board that shadows the console's work RAM, an accessor
# that returns the board's 8 KiB, or a state size that omits the window.
# Timeout: 10 s floor; the body is 32 KiB, so the probe hash and the copy are linear over it.
foreach(case IN ITEMS map window state)
  cogmaster_add_test(NAME cart.music_editor.${case} COMMAND cogmaster-test-music_editor ${case}
    LABELS cart portable TIMEOUT 10)
endforeach()

# The SG-1000 Terebi Oekaki: a headerless 8 KiB body carrying "annakmn" at $13B3 probes as board 19
# on the SG-1000 with the 16 KiB page mirroring $0000-$3FFF at $4000-$7FFF. A $6000 write with bit 0
# clear latches the Y sample (y - 1 clamped to 0..191, then + $20) and with bit 0 set the X sample
# (x - 1 clamped to 4..251); $8000 reads the pen port only (0 touching) with no BUSY bit 7; $A000
# reads the latched sample unconditionally and a $A000 write is a no-op. The latch lives in
# mapper.ctrl and survives a save at the SG-1000 base size.
add_executable(cogmaster-test-terebi ${CMAKE_CURRENT_LIST_DIR}/test_terebi.c)
target_include_directories(cogmaster-test-terebi PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-terebi PRIVATE cogmaster::cogmaster)
cogmaster_warnings(cogmaster-test-terebi)
# Fault prevented: a signature that names the wrong board or machine, a $6000 write that latches the
# wrong axis or drops the clamp, a $8000 that synthesizes the BUSY bit 7 its comment describes, a
# $A000 that returns 0 with the pen up, a $A000 write that changes the latch, a page that reads past
# the image, or a state size that carries RAM the board does not map.
# Timeout: 10 s floor; the body is 8 KiB, so the probe hash and the copy are linear over it.
foreach(case IN ITEMS map latch state)
  cogmaster_add_test(NAME cart.terebi.${case} COMMAND cogmaster-test-terebi ${case}
    LABELS cart portable TIMEOUT 10)
endforeach()
