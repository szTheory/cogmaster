# Fault prevented: a board the header declares with no entry in the runner's
# name table or in scripts/library.sh's vocabulary, so a diagnose run over a
# title on that board counts its row malformed and drops it from coverage.
# The header's board constants, the table --probe and --diagnose print, and the
# list library.sh accepts must all name the same boards.
cmake_minimum_required(VERSION 3.25)
if(NOT ROOT)
  message(FATAL_ERROR "vocabulary: ROOT is required")
endif()

file(READ "${ROOT}/include/cogmaster.h" header)
file(READ "${ROOT}/runner/probe.c" probe)
file(READ "${ROOT}/scripts/library.sh" library)

# The board constants, numbered 1..N; the COGMASTER_BOARD_SOURCE_* step words
# are not boards and are left out.
string(REGEX MATCHALL "COGMASTER_BOARD_[A-Z0-9_]+ [0-9]+u" header_entries "${header}")
set(board_numbers "")
foreach(entry IN LISTS header_entries)
  if(entry MATCHES "^COGMASTER_BOARD_SOURCE_")
    continue()
  endif()
  if(entry MATCHES "^COGMASTER_BOARD_[A-Z0-9_]+ ([0-9]+)u$")
    list(APPEND board_numbers "${CMAKE_MATCH_1}")
  endif()
endforeach()
list(LENGTH board_numbers board_count)
if(board_count EQUAL 0)
  message(FATAL_ERROR "vocabulary: include/cogmaster.h declares no board constants")
endif()
set(next_number 1)
foreach(number IN LISTS board_numbers)
  if(NOT number EQUAL next_number)
    message(FATAL_ERROR "vocabulary: the board constants break the 1..N sequence at ${next_number}")
  endif()
  math(EXPR next_number "${next_number}+1")
endforeach()

# The runner's name table: the vocabulary --probe and --diagnose print.
string(REGEX MATCH "static const char \\*const names\\[\\] = \\{([^}]*)\\}" names_table "${probe}")
if(names_table STREQUAL "")
  message(FATAL_ERROR "vocabulary: runner/probe.c has no board name table")
endif()
string(REGEX MATCHALL "[a-z][a-z0-9_]*" probe_names "${CMAKE_MATCH_1}")

# The list scripts/library.sh accepts a mapper word from.
string(REGEX MATCH "boards = \"([^\"]*)\"" library_list "${library}")
if(library_list STREQUAL "")
  message(FATAL_ERROR "vocabulary: scripts/library.sh has no boards list")
endif()
string(REPLACE " " ";" library_names "${CMAKE_MATCH_1}")

foreach(word IN LISTS probe_names)
  if(NOT word IN_LIST library_names)
    message(FATAL_ERROR "vocabulary: library.sh's boards list has no ${word}, so a diagnose row on that board counts malformed")
  endif()
endforeach()
foreach(word IN LISTS library_names)
  if(NOT word IN_LIST probe_names)
    message(FATAL_ERROR "vocabulary: library.sh lists ${word}, which probe.c never prints")
  endif()
endforeach()

# One word for the header's zero (no board) and one for each board constant.
math(EXPR wanted "${board_count}+1")
list(LENGTH probe_names probe_count)
list(LENGTH library_names library_count)
if(NOT probe_count EQUAL wanted)
  message(FATAL_ERROR "vocabulary: the header declares ${board_count} boards but probe.c names ${probe_count} words")
endif()
if(NOT library_count EQUAL wanted)
  message(FATAL_ERROR "vocabulary: the header declares ${board_count} boards but library.sh lists ${library_count} words")
endif()
message(STATUS "vocabulary: ${board_count} boards agree across the header, the probe and library.sh")
