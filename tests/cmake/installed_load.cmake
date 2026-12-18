# Shipped-artifact load check, run after packaging as
#   cmake -DZIP=<libretro zip> -DHEADER=<libretro/libretro.h> -DWORK=<scratch dir>
#         [-DCMAKE_C_COMPILER=<cc>] -P installed_load.cmake
# Fault prevented: a packaged core that cannot be loaded, or whose
# self-description disagrees with the info file in its own zip or with the
# vendored header's API version, so the artifact a user installs is checked and
# not only the artifact the tree builds.
#
# The zip is untrusted input. Only its cores/cogmaster_libretro.* and
# info/cogmaster_libretro.info members are read, the info is parsed as one
# quoted key per line, and no value reaches a shell. The loader source below is
# written into WORK and compiled with the compiler named by -DCMAKE_C_COMPILER
# when one is passed, otherwise with the compiler find_program(cc) finds. Four
# controls must be refused: a copy of the core with its first byte flipped, a changed corename,
# a changed version, and a changed API version. The script exits 0 only after
# all four refusals, so each comparison is an assertion that can fail.
foreach(var ZIP HEADER WORK)
  if("${${var}}" STREQUAL "")
    message(FATAL_ERROR "installed_load: -D${var}=... is required")
  endif()
endforeach()
# Fault prevented: the recursive removal below turning a mistyped caller path
# into data loss, by removing the tree, a filesystem root or an ancestor of the
# tree. The caller supplies WORK, so a root path in any spelling, the
# repository and any ancestor of it are all refused before anything is removed.
# Symlinks are resolved and case is folded first, so a differently cased
# spelling on a case-insensitive filesystem and a path routed through a
# symlinked component into the tree are refused too.
#
# Resolve a path through symlinks: the path itself when it exists, otherwise
# the nearest existing ancestor with the not-yet-created remainder appended (a
# component that does not exist cannot be a symlink). The path is not collapsed
# lexically first, because "link/.." follows the link to its target's parent and
# a lexical ".." would name a different directory. file(REAL_PATH) warns on a
# path that does not exist, so it is only asked about existing ones.
if(POLICY CMP0152)
  # Resolve "link/.." through the link, as the removal below does; the old
  # lexical behaviour would name a different directory and miss the tree.
  cmake_policy(SET CMP0152 NEW)
endif()
function(installed_load_real_path out path)
  if(EXISTS "${path}")
    file(REAL_PATH "${path}" real)
  else()
    get_filename_component(parent "${path}" DIRECTORY)
    get_filename_component(leaf "${path}" NAME)
    if(parent STREQUAL path OR parent STREQUAL "")
      get_filename_component(real "${path}" ABSOLUTE)
    else()
      installed_load_real_path(parent_real "${parent}")
      string(REGEX REPLACE "/$" "" parent_base "${parent_real}")
      if("${parent_base}" STREQUAL "")
        get_filename_component(real "${path}" ABSOLUTE)
      else()
        set(real "${parent_base}/${leaf}")
      endif()
    endif()
  endif()
  set(${out} "${real}" PARENT_SCOPE)
endfunction()
installed_load_real_path(work_real "${WORK}")
installed_load_real_path(repo_real "${CMAKE_CURRENT_LIST_DIR}/../..")
# One spelling for the comparison: a run of separators is one separator, and
# case is folded because a case-insensitive filesystem maps every spelling of
# a path to one directory. (get_filename_component keeps a leading "//".)
string(REGEX REPLACE "/+" "/" work_cmp "${work_real}")
string(REGEX REPLACE "/+" "/" repo_cmp "${repo_real}")
string(TOLOWER "${work_cmp}" work_cmp)
string(TOLOWER "${repo_cmp}" repo_cmp)
set(unsafe_work FALSE)
if("${work_cmp}" MATCHES "^/+$" OR "${work_cmp}" MATCHES "^[a-z]:/?$"
   OR "${work_cmp}" STREQUAL "${repo_cmp}")
  set(unsafe_work TRUE)
endif()
string(LENGTH "${work_cmp}" work_len)
string(LENGTH "${repo_cmp}" repo_len)
if(NOT unsafe_work AND work_len LESS repo_len)
  string(SUBSTRING "${repo_cmp}" 0 ${work_len} repo_prefix)
  string(SUBSTRING "${repo_cmp}" ${work_len} 1 repo_sep)
  if("${repo_prefix}" STREQUAL "${work_cmp}" AND "${repo_sep}" STREQUAL "/")
    set(unsafe_work TRUE)
  endif()
endif()
if(unsafe_work)
  message(FATAL_ERROR "installed_load: refusing unsafe WORK: pass a scratch directory outside the repository")
endif()
if(NOT EXISTS "${ZIP}")
  message(FATAL_ERROR "installed_load: ${ZIP} does not exist")
endif()
if(NOT EXISTS "${HEADER}")
  message(FATAL_ERROR "installed_load: ${HEADER} does not exist")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(extract "${WORK}/extract")
file(ARCHIVE_EXTRACT INPUT "${ZIP}" DESTINATION "${extract}")

file(GLOB cores LIST_DIRECTORIES false RELATIVE "${extract}"
  "${extract}/cores/cogmaster_libretro.*")
list(LENGTH cores core_count)
if(core_count EQUAL 0)
  message(FATAL_ERROR "installed_load: ${ZIP} has no cores/cogmaster_libretro.* member")
endif()
if(NOT core_count EQUAL 1)
  message(FATAL_ERROR "installed_load: ${ZIP} has ${core_count} cores/cogmaster_libretro.* members, expected one: ${cores}")
endif()
set(info "info/cogmaster_libretro.info")
if(NOT EXISTS "${extract}/${info}")
  message(FATAL_ERROR "installed_load: ${ZIP} has no ${info} member")
endif()

# One quoted value per key, exactly one line for it; any other shape is refused.
function(installed_load_info_value out path key)
  file(STRINGS "${path}" found REGEX "^${key}[ \t]*=[ \t]*\"[^\"]+\"[ \t]*$")
  list(LENGTH found count)
  if(NOT count EQUAL 1)
    message(FATAL_ERROR "installed_load: ${path} holds ${count} ${key} lines, expected one quoted value")
  endif()
  if(NOT found MATCHES "^${key}[ \t]*=[ \t]*\"([^\"]+)\"[ \t]*$")
    message(FATAL_ERROR "installed_load: ${path} has an unexpected ${key} shape")
  endif()
  set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()

installed_load_info_value(corename "${extract}/${info}" corename)
installed_load_info_value(display_version "${extract}/${info}" display_version)

file(STRINGS "${HEADER}" api_lines REGEX "^#define[ \t]+RETRO_API_VERSION[ \t]+[0-9]+")
list(LENGTH api_lines api_count)
if(NOT api_count EQUAL 1)
  message(FATAL_ERROR "installed_load: ${HEADER} holds ${api_count} RETRO_API_VERSION defines, expected one")
endif()
if(NOT api_lines MATCHES "^#define[ \t]+RETRO_API_VERSION[ \t]+([0-9]+)")
  message(FATAL_ERROR "installed_load: ${HEADER} has an unexpected RETRO_API_VERSION shape")
endif()
set(api_version "${CMAKE_MATCH_1}")

file(WRITE "${WORK}/loader.c" [==[
/* Loads a shipped libretro core and compares its self-description: the
   library name, the library version and the API version, then runs init and
   deinit. Each refusal prints one distinct diagnostic and exits with its own
   status: 2 dlopen, 3 library_name, 4 library_version, 5 api_version, 6 a
   missing entry point. */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libretro.h"

typedef void (*get_info_fn)(struct retro_system_info *);
typedef unsigned (*api_fn)(void);
typedef void (*void_fn)(void);

/* ISO C forbids casting void * to a function pointer, so the address is
   copied byte for byte, as tests/libretro/host.c does. */
static int resolve(void *handle, const char *name, void *out, size_t size)
{
    void *p = dlsym(handle, name);
    if (p == NULL) {
        fprintf(stderr, "installed_load: missing %s\n", name);
        return 0;
    }
    memcpy(out, &p, size);
    return 1;
}

int main(int argc, char **argv)
{
    struct retro_system_info info;
    get_info_fn get_info = NULL;
    api_fn api = NULL;
    void_fn init = NULL, deinit = NULL;
    unsigned api_expected, api_got;
    void *h;

    if (argc != 5) {
        fprintf(stderr, "usage: installed-load <core> <corename> <version> <api>\n");
        return 1;
    }
    h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (h == NULL) {
        fprintf(stderr, "installed_load: dlopen %s\n", dlerror());
        return 2;
    }
    if (!resolve(h, "retro_get_system_info", &get_info, sizeof get_info) ||
        !resolve(h, "retro_api_version", &api, sizeof api) ||
        !resolve(h, "retro_init", &init, sizeof init) ||
        !resolve(h, "retro_deinit", &deinit, sizeof deinit)) {
        return 6;
    }
    memset(&info, 0, sizeof info);
    get_info(&info);
    if (info.library_name == NULL || strcmp(info.library_name, argv[2]) != 0) {
        fprintf(stderr, "installed_load: library_name \"%s\", expected \"%s\"\n",
                info.library_name != NULL ? info.library_name : "(null)", argv[2]);
        return 3;
    }
    if (info.library_version == NULL || strcmp(info.library_version, argv[3]) != 0) {
        fprintf(stderr, "installed_load: library_version \"%s\", expected \"%s\"\n",
                info.library_version != NULL ? info.library_version : "(null)", argv[3]);
        return 4;
    }
    api_expected = (unsigned)strtoul(argv[4], NULL, 10);
    api_got = api();
    if (api_got != api_expected) {
        fprintf(stderr, "installed_load: api_version %u, expected %u\n", api_got, api_expected);
        return 5;
    }
    init();
    deinit();
    dlclose(h);
    return 0;
}
]==])

get_filename_component(header_dir "${HEADER}" DIRECTORY)
if(DEFINED CMAKE_C_COMPILER AND NOT "${CMAKE_C_COMPILER}" STREQUAL "")
  set(compiler "${CMAKE_C_COMPILER}")
else()
  find_program(compiler NAMES cc)
endif()
if(NOT compiler)
  message(FATAL_ERROR "installed_load: no C compiler; set -DCMAKE_C_COMPILER=...")
endif()
set(dl "")
if(NOT CMAKE_HOST_APPLE)
  set(dl -ldl)
endif()
execute_process(COMMAND "${compiler}" "-I${header_dir}" -o "${WORK}/installed-load" "${WORK}/loader.c" ${dl}
  RESULT_VARIABLE compile_rc OUTPUT_VARIABLE compile_out ERROR_VARIABLE compile_out)
if(NOT compile_rc EQUAL 0)
  message(FATAL_ERROR "installed_load: ${compiler} did not compile the loader:\n${compile_out}")
endif()

# The positive load: the shipped core's name, version and API agree with the
# info inside the same zip and with the vendored header, and init/deinit run.
execute_process(COMMAND "${WORK}/installed-load" "${extract}/${cores}" "${corename}"
    "${display_version}" "${api_version}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "installed_load: ${cores} did not load: exit ${rc}\n${out}")
endif()
message(STATUS "installed_load: ${cores} loads as \"${corename}\" \"${display_version}\" API ${api_version}")

# Control 1: the first byte (the ELF or Mach-O magic) flipped, so dlopen must
# refuse the copy; any later or different refusal would not prove the load path.
set(core_name "${cores}")
get_filename_component(core_name "${core_name}" NAME)
file(COPY "${extract}/${cores}" DESTINATION "${WORK}")
set(corrupt "${WORK}/${core_name}")
file(READ "${corrupt}" magic OFFSET 0 LIMIT 1 HEX)
math(EXPR flipped "0x${magic} ^ 255")
math(EXPR d1 "${flipped} / 64")
math(EXPR d2 "(${flipped} / 8) % 8")
math(EXPR d3 "${flipped} % 8")
execute_process(COMMAND sh -c "printf '\\${d1}${d2}${d3}' | dd of=\"$1\" bs=1 seek=0 conv=notrunc 2>/dev/null"
  sh "${corrupt}" RESULT_VARIABLE dd_rc)
file(READ "${corrupt}" after OFFSET 0 LIMIT 1 HEX)
if(NOT dd_rc EQUAL 0 OR after STREQUAL magic)
  message(FATAL_ERROR "installed_load: could not flip the first byte of the copied core")
endif()
execute_process(COMMAND "${WORK}/installed-load" "${corrupt}" "${corename}" "${display_version}"
    "${api_version}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(rc EQUAL 0)
  message(FATAL_ERROR "installed_load: the core with its first byte flipped was accepted")
endif()
if(NOT out MATCHES "installed_load: dlopen")
  message(FATAL_ERROR "installed_load: the flipped core exited ${rc} without the dlopen diagnostic:\n${out}")
endif()
message(STATUS "installed_load: a core with its first byte flipped is refused at dlopen (exit ${rc})")

# Control 2: the info's corename replaced with another name, so the shipped
# core must fail the library_name comparison by that name.
file(READ "${extract}/${info}" info_text)
string(REGEX REPLACE "corename[ \t]*=[ \t]*\"[^\"]+\"" "corename = \"installed_load_other\""
  changed_text "${info_text}")
if(changed_text STREQUAL info_text)
  message(FATAL_ERROR "installed_load: could not change the corename in ${info}")
endif()
file(WRITE "${WORK}/changed.info" "${changed_text}")
installed_load_info_value(changed_name "${WORK}/changed.info" corename)
execute_process(COMMAND "${WORK}/installed-load" "${extract}/${cores}" "${changed_name}"
    "${display_version}" "${api_version}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(rc EQUAL 0)
  message(FATAL_ERROR "installed_load: a changed corename was accepted")
endif()
if(NOT rc EQUAL 3 OR NOT out MATCHES "installed_load: library_name")
  message(FATAL_ERROR "installed_load: the changed corename exited ${rc} without the library_name diagnostic:\n${out}")
endif()
message(STATUS "installed_load: a changed corename is refused by the name comparison (exit ${rc})")

# Control 3: a different version string passed to the loader, so the shipped
# core must fail the library_version comparison. The value differs from the
# real one by construction, so this control cannot silently become a no-op.
set(wrong_version "${display_version}-other")
execute_process(COMMAND "${WORK}/installed-load" "${extract}/${cores}" "${corename}"
    "${wrong_version}" "${api_version}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(rc EQUAL 0)
  message(FATAL_ERROR "installed_load: a changed version was accepted")
endif()
if(NOT rc EQUAL 4 OR NOT out MATCHES "installed_load: library_version")
  message(FATAL_ERROR "installed_load: the changed version exited ${rc} without the library_version diagnostic:\n${out}")
endif()
message(STATUS "installed_load: a changed version is refused by the version comparison (exit ${rc})")

# Control 4: a different API version passed to the loader, so the shipped core
# must fail the api_version comparison. One above the real value can never
# match, so this control cannot silently become a no-op either.
math(EXPR wrong_api "${api_version} + 1")
execute_process(COMMAND "${WORK}/installed-load" "${extract}/${cores}" "${corename}"
    "${display_version}" "${wrong_api}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(rc EQUAL 0)
  message(FATAL_ERROR "installed_load: a changed API version was accepted")
endif()
if(NOT rc EQUAL 5 OR NOT out MATCHES "installed_load: api_version")
  message(FATAL_ERROR "installed_load: the changed API version exited ${rc} without the api_version diagnostic:\n${out}")
endif()
message(STATUS "installed_load: a changed API version is refused by the API comparison (exit ${rc})")

file(REMOVE_RECURSE "${WORK}")
