# The bus and the run loop: images run through the public API, with the
# beam and the CPU read through src/internal.h.
add_executable(cogmaster-test-bus ${CMAKE_CURRENT_LIST_DIR}/test_bus.c)
target_include_directories(cogmaster-test-bus PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-bus PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-bus PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-bus)

# The SG-1000 memory map and TMS9918A port decode, read through the bus.
add_executable(cogmaster-test-sg-bus ${CMAKE_CURRENT_LIST_DIR}/test_sg.c)
target_include_directories(cogmaster-test-sg-bus PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-sg-bus PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-sg-bus PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-sg-bus)

# The read-substitution apply path: a registered code changes the byte a
# cartridge read returns, read through the bus and the internal add.
add_executable(cogmaster-test-cheat ${CMAKE_CURRENT_LIST_DIR}/test_cheat.c)
target_include_directories(cogmaster-test-cheat PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-cheat PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-cheat PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-cheat)

# Fault prevented: a registered code that fails to change the byte a cartridge
# read returns, changes a neighbour it does not name, or a peek that disagrees
# with the CPU read, on any profile the cartridge answer reaches.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.substitutes
  COMMAND cogmaster-test-cheat substitutes ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a compare byte that differs from the image byte
# substituting anyway, or a code patching an address it does not name.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.no_match
  COMMAND cogmaster-test-cheat no_match ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a substitution answering while $3E bit 6 has the cartridge
# off, so a read returns a byte no device drives.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.cart_off
  COMMAND cogmaster-test-cheat cart_off ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a peek that moves the beam, records a fault or counts an
# open-bus read, so observing a patched byte changes the run.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.peek
  COMMAND cogmaster-test-cheat peek ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a substituted read recorded as a fault, so a host tracing a
# run learns of an unmapped read that never happened.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.no_fault
  COMMAND cogmaster-test-cheat no_fault ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a substitution sitting on the cartridge-RAM branch instead
# of the cartridge answer, patching a RAM byte the ROM never supplied.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.cart_ram
  COMMAND cogmaster-test-cheat cart_ram ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a banked-board substitution that ignores the mapped bank, or
# that stops patching the Sega board's fixed first 1 KiB.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.bank
  COMMAND cogmaster-test-cheat bank ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a code patching a data byte but not the fetched operand, so
# the substituted value never changes execution.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.fetch
  COMMAND cogmaster-test-cheat fetch ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a full 64-code table reading outside itself at one of the
# 65,536 addresses, so a patched read returns a byte no device supplied.
# Timeout: 60 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.sweep
  COMMAND cogmaster-test-cheat sweep ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 60)

# Fault prevented: a stored Pro Action Replay byte that never reaches work RAM,
# lands on every add instead of once per frame, vanishes after a host poke, is
# written after the frame's CPU so the guest's own store loses to it, or whose
# write changes the bus last-data byte, records a fault or moves the beam.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.write_frame
  COMMAND cogmaster-test-cheat write_frame ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a write that ignores the restored $3E bit 4 and patches a
# deselected RAM chip, or one shadowed by an SG RAM window's own RAM buffer
# instead of landing in it.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.write_select
  COMMAND cogmaster-test-cheat write_select ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a later slot losing to an earlier one at a shared address, an
# adjacent address clobbered, a Game Genie entry writing RAM, or a zero-count
# table still touching memory.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME core.cheat.write_order
  COMMAND cogmaster-test-cheat write_order ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 10)

# Fault prevented: an address the core can never patch accepted, so the code is
# silently inert; a refusal that mutates the table; or a 65th code stored past
# the fixed capacity instead of refused.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME core.cheat.bounds
  COMMAND cogmaster-test-cheat bounds ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 10)

# Fault prevented: a Pro Action Replay add accepted outside work RAM or a Game
# Genie add refusing a shipped-legal address, the ROM_ONLY image-size or SG
# RAM-window rule applied to the wrong kind, the SG-1000 profile refusal made
# kind-dependent, a 12-byte legacy caller misread, a Pro Action Replay entry
# disturbing a Game Genie substitution, or a 65th mixed code stored past the
# one capacity instead of refused.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME core.cheat.kind
  COMMAND cogmaster-test-cheat kind ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 10)

# Fault prevented: an X-Terminator write that runs while the CPU has masked
# interrupts or the VDP has not enabled the frame interrupt, an IM 2 guest
# receiving it, the $3E bit-4 deselection ignored, or the shared work-RAM seam
# moving a tick, beam, counter, fault or bus last-data byte.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME core.cheat.xt_gates
  COMMAND cogmaster-test-cheat xt_gates ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 10)

# Fault prevented: a later code shadowing an earlier match at the same address,
# or a failed compare byte treated as a match, so the wrong byte is substituted.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME core.cheat.tie_break
  COMMAND cogmaster-test-cheat tie_break ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 10)

# Fault prevented: an SMS2 host forcing an SG RAM-window image past the address
# bounds and getting a code the window answers before the patch, silently inert.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME bus.cheat.sg_window_refused
  COMMAND cogmaster-test-cheat sg_window_refused ${PROJECT_BINARY_DIR}/fixtures
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a host's codes kept across a successful load, lost on a
# refused one or on a soft or power reset, or a clear that leaves one behind.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME core.cheat.lifecycle
  COMMAND cogmaster-test-cheat lifecycle ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 10)

# Fault prevented: a state load that leaves the patch missing until the next
# frame, a re-apply that ignores the restored $3E, or a second instance
# inheriting the first instance's codes.
# Timeout: 10 s floor, provisional: no measured run yet.
cogmaster_add_test(NAME core.cheat.reapply
  COMMAND cogmaster-test-cheat reapply ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 10)

# Fault prevented: an SG-1000 with 8 KiB of RAM mirroring, a mapper or 3-D
# glasses write reaching $FFF8-$FFFF, a $3E latch, a VDP data/control port at
# $40/$41, or a $DC-$DF read answered by the open bus instead of a pad; or an
# SG-1000 RAM-window board whose window is not answered before the mapper and
# the work RAM; or an SC-3000 whose $3E/$3F write latches a mapper register,
# whose 2 KiB state is accepted by the 1 KiB SG-1000, or whose second KiB or
# $800 mirror period is wrong; or a Codemasters cartridge on an SG-1000-family
# profile dereferencing the cartridge RAM the family never allocates.
foreach(case IN ITEMS board codemasters dahjee_a dahjee_b ram ports sc3000_map sc3000_ram tie)
  # Timeout: 10 s floor; a fixed handful of bus accesses, run once.
  cogmaster_add_test(NAME bus.sg.${case} COMMAND cogmaster-test-sg-bus sg_${case}
    LABELS bus portable TIMEOUT 10)
endforeach()

# Fault prevented: a Game Gear with $3E bit 6 set faulting or silently dropping a $FFFC-$FFFF write
# instead of reaching the Sega mapper, on either the RAM-off or the RAM-on path.
# Timeout: 10 s floor; a fixed handful of bus accesses, run once.
cogmaster_add_test(NAME bus.gg_fffc_mapper COMMAND cogmaster-test-bus gg_fffc_mapper
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a run_frame call that runs past its frame by more than one
# step, or frames whose lengths drift from 179,208 ticks (214,092 on PAL), so
# a jammed image could hold the host past its frame time.
foreach(case IN ITEMS halt_bound.di halt_bound.di_pal halt_bound.ei_masked frame_origin)
  # Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
  cogmaster_add_test(NAME bus.${case} COMMAND cogmaster-test-bus ${case}
    LABELS bus portable TIMEOUT 10)
endforeach()

# Fault prevented: a frame interrupt that never reaches the CPU, or reaches
# it more than once a frame because a status read does not release /INT.
# Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME bus.halt_bound.ie_positive COMMAND cogmaster-test-bus
  halt_bound.ie_positive LABELS bus portable TIMEOUT 10)

# Fault prevented: an instruction whose T-state total is wrong, so every
# later access on the beam lands off its real tick; or a port write that
# lands at the wrong video-memory address.
# Timeout: 10 s floor; 2 x 0.00 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME bus.stamps COMMAND cogmaster-test-bus stamps
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a jammed image hammering the VDP ports holding the host
# past its frame time.
# Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME bus.hostile_vdp_loop COMMAND cogmaster-test-bus hostile_vdp_loop
  LABELS bus portable TIMEOUT 10)

# Fault prevented: an undefined ED opcode that runs silently, so the first
# fault a host reads names nothing.
# Timeout: 10 s floor; 2 x 0.00 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME fault.ed_undefined COMMAND cogmaster-test-bus fault.ed_undefined
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a read of a port nothing drives that returns a value
# silently, so a host tracing a broken image learns nothing about where it
# went wrong.
# Timeout: 10 s floor; 2 x 0.00 s, slowest of 2 runs, run 39376644025, provisional.
cogmaster_add_test(NAME fault.unmapped_read COMMAND cogmaster-test-bus fault.unmapped_read
  LABELS bus portable TIMEOUT 10)

# Fault prevented: a write that lands nowhere, a write to ROM or a mapper
# value past the image passing unrecorded, or a probe shipped software makes
# taking the first-fault record, so the record no longer names the real
# fault.
foreach(case IN ITEMS unmapped_write rom_write mapper_range not_faults)
  # Timeout: 10 s floor; 2 x 0.02 s, slowest of 2 runs, run 39376644025, provisional.
  cogmaster_add_test(NAME fault.${case} COMMAND cogmaster-test-bus fault.${case}
    LABELS bus portable TIMEOUT 10)
endforeach()

# The VDP's timing half: counters, ports, status and the Pause NMI tick.
add_executable(cogmaster-test-vdp ${CMAKE_CURRENT_LIST_DIR}/test_vdp.c)
target_include_directories(cogmaster-test-vdp PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-vdp PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-vdp PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-vdp)

# Fault prevented: a counter read, port, status flag or decode that differs
# from the documented hardware, or a Pause NMI a line early or late, which
# moves every raster effect and pause handler that reads the counters.
foreach(case IN ITEMS background vcounter.ntsc vcounter.pal hcounter control_port data_port status
                      port_decode pause_nmi)
  # Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
  cogmaster_add_test(NAME vdp.${case} COMMAND cogmaster-test-vdp ${case}
    LABELS portable vdp TIMEOUT 10)
endforeach()
