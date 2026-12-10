# The core library through its public header. One executable runs each case
# named on its command line; it also sees src/internal.h, so it can compare
# the frame with the test card's pixel function.
add_executable(cogmaster-test-core ${CMAKE_CURRENT_LIST_DIR}/test_core.c)
target_include_directories(cogmaster-test-core PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-core PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-core PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-core)

foreach(case IN ITEMS testcard.static testcard.boundaries testcard.all_colours testcard.full_field
    info load.profile_rejected load.profiles load.sizes load.rejected_unchanged load.board
    boot.handoff api.size_tags
    api.statuses api.first_released_sizes
    create.allocator frame.pitch_wide)
  # Timeout: 10 s floor; 2 x 0.06 s, slowest of 2 runs, run 39376644025, provisional.
  cogmaster_add_test(NAME core.${case}
    COMMAND cogmaster-test-core ${case}
    LABELS core portable TIMEOUT 10)
endforeach()

# Fault prevented: a peek that changes what it reads (a status clear, a
# read-buffer refill, an open-bus count, a fault record), so the runner's
# mailbox reading changes the run it measures; or a peek that returns a
# byte the CPU would not read.
foreach(case IN ITEMS peek.no_side_effects peek.args)
  # Timeout: 10 s floor; 2 x 0.01 s, slowest of 2 runs, run 39376644025, provisional.
  cogmaster_add_test(NAME core.${case}
    COMMAND cogmaster-test-core ${case}
    LABELS core portable TIMEOUT 10)
endforeach()

# Fault prevented: a frame, frame copy or state save and load that calls the
# allocator after load, which a host running a frame from an audio callback
# or a fixed-memory target cannot accept.
cogmaster_add_test(NAME core.no_alloc_after_load
  COMMAND cogmaster-test-core no_alloc_after_load
  LABELS perf portable TIMEOUT 10)

# The internal state visitor and the first-fault recorder, called directly
# beside the public state path.
add_executable(cogmaster-test-state ${CMAKE_CURRENT_LIST_DIR}/test_state.c)
target_include_directories(cogmaster-test-state PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cogmaster-test-state PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-state PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-state)

# Fault prevented: a legacy-mode state that does not save and reload to the same bytes, so a
# field the legacy sprite scan writes is missing from the record; and a loader that accepts a
# legacy slot set no scan can produce, or refuses one it can.
# Fault prevented: a public save or load that allocates or writes past the caller's size, a
# system-RAM write that does not survive save and load, or an accessor pointer that moves across
# a load or a reset.
foreach(case IN ITEMS state.round_trip state.record_sweep state.rejects_header state.fault_table
    state.frame_counter
    state.legacy_roundtrip state.legacy_sprite_bounds state.mapper
    state.public_roundtrip state.system_ram_persist
    fault.empty_after_create fault.first_wins fault.reset_clears fault.state_round_trip
    api.error_changes_nothing)
  # Timeout: 10 s floor; 2 x 0.26 s, slowest of 2 runs, run 39376644025, provisional.
  # The cases that run a whole sweep take 4.0 s, 1.6 s and 1.2 s here with sound on
  # (macOS x64 timed out at 10 s, run 42713186331), so they get 60 s, provisional.
  set(state_timeout 10)
  if(case STREQUAL "state.record_sweep" OR case STREQUAL "state.mapper"
      OR case STREQUAL "state.legacy_sprite_bounds")
    set(state_timeout 60)
  endif()
  cogmaster_add_test(NAME core.${case}
    COMMAND cogmaster-test-state ${case}
    LABELS core portable TIMEOUT ${state_timeout})
endforeach()

# The frozen pixel layout's recorded matrix: a save at every frame for 600
# frames, loaded into a fresh instance and compared with the straight run,
# including get_frame straight after a load and before any run_frame, beside
# the candidate layouts that drop one or more pixel buffers.
add_executable(cogmaster-test-state-proof ${CMAKE_CURRENT_LIST_DIR}/test_state_proof.c
  ${PROJECT_SOURCE_DIR}/runner/save.c ${PROJECT_SOURCE_DIR}/runner/clock.c)
target_include_directories(cogmaster-test-state-proof PRIVATE ${PROJECT_SOURCE_DIR}/src
  ${PROJECT_SOURCE_DIR}/runner)
target_compile_definitions(cogmaster-test-state-proof PRIVATE _POSIX_C_SOURCE=200809L)
target_link_libraries(cogmaster-test-state-proof PRIVATE cogmaster::cogmaster)
set_target_properties(cogmaster-test-state-proof PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/tests)
cogmaster_warnings(cogmaster-test-state-proof)
# Full natively, a named subset under cross-compilation: -DLIST is spelled as a
# compile definition so the scenario list is chosen at configure time.
if(CMAKE_CROSSCOMPILING)
  target_compile_definitions(cogmaster-test-state-proof PRIVATE COGMASTER_STATE_PROOF_SUBSET=1)
endif()

# Fault prevented: a saved layout that loses a mid-picture or frozen Game Gear
# row, or a get_frame straight after a load that depends on instance history.
# Timeout: 120 s provisional; 2 x 17 s measured locally, settled from the
# phase's hosted run.
cogmaster_add_test(NAME core.state.layout_matrix
  COMMAND cogmaster-test-state-proof layout_matrix ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 120)

file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/tests/state-saves)

# Fault prevented: a trace record or dropped audio from the discarded timeline
# surviving a load, so a draining host sees records the restored machine never
# made; or a restored battery span a host flush skips, so new save bytes are
# lost.
# Timeout: 60 s provisional; settled from the phase's hosted run.
cogmaster_add_test(NAME core.state.trace_cleared
  COMMAND cogmaster-test-state-proof trace_cleared ${PROJECT_BINARY_DIR}/fixtures
          ${PROJECT_BINARY_DIR}/tests/state-saves
  LABELS core portable TIMEOUT 60)
# Timeout: 120 s provisional for the 600-load rewind, settled from the phase's
# hosted run.
cogmaster_add_test(NAME core.state.battery_flush
  COMMAND cogmaster-test-state-proof battery_flush ${PROJECT_BINARY_DIR}/fixtures
          ${PROJECT_BINARY_DIR}/tests/state-saves
  LABELS core portable TIMEOUT 120)

# Fault prevented: a saved struct byte that no pass visits and no reviewed
# allowlist entry names, so a later field addition hides in padding.
# Timeout: 60 s provisional, settled from the phase's hosted run.
cogmaster_add_test(NAME core.state.coverage
  COMMAND cogmaster-test-state-proof coverage ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 60)

# Fault prevented: hidden in-flight state that survives a load and changes the
# next frame or audio; a saved state that does not re-save to the same bytes.
# Timeout: 300 s provisional; the fork sweep is the phase's heaviest native
# test (12.8 s local) and settles from the phase's hosted run.
cogmaster_add_test(NAME core.state.fork
  COMMAND cogmaster-test-state-proof fork ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 300)

# A save, load and re-save is byte-equal on every profile and board, and each
# device's omission control is overwritten by a load and survives blob mutation.
# Timeout: 60 s provisional, settled from the phase's hosted run.
cogmaster_add_test(NAME core.state.resave_equal
  COMMAND cogmaster-test-state-proof resave_equal ${PROJECT_BINARY_DIR}/fixtures
  LABELS core portable TIMEOUT 60)

# Fault prevented: a rewind step that replays to a different picture or sound,
# or a ring that allocates per step instead of once before the loop.
# Timeout: 60 s provisional; the 16-back replay is 2,176 replayed frames,
# settled from the phase's hosted run.
cogmaster_add_test(NAME core.state.rewind
  COMMAND cogmaster-test-state-proof rewind
  LABELS core portable TIMEOUT 60)

# Fault prevented: a speculative frame whose audio or hidden side effect
# survives the rollback and changes the shown frame, or a step that runs past
# one frame.
# Timeout: 60 s provisional; settled from the phase's hosted run.
cogmaster_add_test(NAME core.state.runahead
  COMMAND cogmaster-test-state-proof runahead
  LABELS core portable TIMEOUT 60)
