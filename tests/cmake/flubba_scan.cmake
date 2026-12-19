# Fault prevented: a copy of the unlicensed FluBBa archive or its ROM member in the tracked tree, or a scan that saw nothing. Inputs: -DROOT -DZIP_DIGEST -DROM_DIGEST.
if(NOT ROOT OR NOT ZIP_DIGEST OR NOT ROM_DIGEST)
  message(FATAL_ERROR "flubba_scan: -DROOT, -DZIP_DIGEST and -DROM_DIGEST are required")
endif()
find_program(flubba_sh sh REQUIRED)
# Hash the NUL-delimited list in the shell, so a tracked name holding ';' or a
# newline can never fall out of a CMake ';' list: the digest is matched in the
# digest output, where it stays first even when the tool escapes the name.
execute_process(COMMAND ${flubba_sh} -c [=[
  root=$1 zip=$2 rom=$3
  if command -v sha256sum >/dev/null 2>&1; then h=sha256sum; else h="shasum -a 256"; fi
  out=$(cd "$root" && git ls-files -z | xargs -0 sh -c 'for p do [ -f "$p" ] && printf "%s\0" "$p"; done; exit 0' sh | xargs -0 $h --) || exit 2
  hit=$(printf '%s\n' "$out" | grep -F -e "$zip" -e "$rom" | head -n 1)
  [ -z "$hit" ] || { printf 'hit:%s\n' "$(printf '%s' "$hit" | sed 's/^[\\]*[0-9a-f]* [ *]//')"; exit 0; }
  printf 'files:%s\n' "$(git -C "$root" ls-files -z | tr '\0' '\n' | wc -l | tr -d ' ')"
]=] sh "${ROOT}" "${ZIP_DIGEST}" "${ROM_DIGEST}"
  OUTPUT_VARIABLE report RESULT_VARIABLE result ERROR_QUIET)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "flubba_scan: git ls-files or the digest tool failed in ${ROOT}")
endif()
if(report MATCHES "^hit:([^\r\n]*)")
  message(FATAL_ERROR "flubba_scan: ${CMAKE_MATCH_1}: digest of the FluBBa archive or ROM")
endif()
string(REGEX MATCH "^files:([0-9]+)" unused "${report}")
if(NOT CMAKE_MATCH_1)
  message(FATAL_ERROR "flubba_scan: the scan printed no file count")
endif()
if(CMAKE_MATCH_1 LESS 400)
  message(FATAL_ERROR "flubba_scan: vacuous scan: ${CMAKE_MATCH_1} files")
endif()
message(STATUS "flubba_scan: ${CMAKE_MATCH_1} files, 0 hits")
