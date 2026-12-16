# Fault prevented: a no-string check that cannot fail. Builds a clean cheat.c whose only quotes are its #include
# lines and a literal-bearing one, and proves the check passes the first and names the second. Implements no policy.
set(cheat_cases ${PROJECT_BINARY_DIR}/policy/cheat_no_strings)
file(REMOVE_RECURSE ${cheat_cases})
file(WRITE ${cheat_cases}/clean/cheat.c
  "#include \"internal.h\"\n\n#include \"cheat.h\"\n\nint cheat_unit;\n")
file(WRITE ${cheat_cases}/dirty/cheat.c
  "#include \"internal.h\"\n\n#include \"cheat.h\"\n\nstatic const char *title = \"Sonic\";\nint cheat_unit;\n")
cogmaster_add_test(NAME policy.cheat_no_strings.self_test.clean
  COMMAND ${CMAKE_COMMAND} -DDIR=${cheat_cases}/clean -DCHECK=cheat_module_strings
    -P ${policy_scripts}/repository.cmake
  LABELS policy TIMEOUT 10)
set(cheat_literal ${CMAKE_COMMAND} -DDIR=${cheat_cases}/dirty -DCHECK=cheat_module_strings
  -P ${policy_scripts}/repository.cmake)
string(REPLACE ";" "$<SEMICOLON>" cheat_literal "${cheat_literal}")
cogmaster_add_test(NAME policy.cheat_no_strings.self_test.literal
  COMMAND ${CMAKE_COMMAND} "-DCMD=${cheat_literal}" -DCODE=1
    "-DREGEX=cheat_module_strings: src/cheat.c carries a string literal outside its #include lines"
    -P ${policy_scripts}/expect_fail.cmake
  LABELS policy TIMEOUT 10)
