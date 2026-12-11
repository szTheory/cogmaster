# The 8x3 control for the in-process screenshot helper. The helper's --flip changes the pixel at (7,3); an image eight
# wide and three tall has neither, so a flip silently changes nothing and the pair compares equal. --flip must refuse
# a small image by name instead, while the same pair still compares equal without it. Two identical 8x3 24-bit BMPs
# (a 54-byte header and 24-byte rows) are written by the shell at test time; the helper is the built target.
# Timeout: 10 s floor; new test, no runs yet.
find_program(compare_sh sh REQUIRED)
set(compare_small_dir ${PROJECT_BINARY_DIR}/tests/compare_small)
file(MAKE_DIRECTORY ${compare_small_dir})
set(compare_small_files ${PROJECT_BINARY_DIR}/tests/compare_small_files)
set(compare_small_run [=[
set -u
helper=$1
dir=$2
fail=0
mkdir -p "$dir"
write_bmp() {
  printf '\102\115' > "$1"
  printf '\176\000\000\000' >> "$1"
  printf '\000\000\000\000' >> "$1"
  printf '\066\000\000\000' >> "$1"
  printf '\050\000\000\000' >> "$1"
  printf '\010\000\000\000' >> "$1"
  printf '\003\000\000\000' >> "$1"
  printf '\001\000' >> "$1"
  printf '\030\000' >> "$1"
  printf '\000\000\000\000' >> "$1"
  printf '\000\000\000\000' >> "$1"
  printf '\000\000\000\000' >> "$1"
  printf '\000\000\000\000' >> "$1"
  printf '\000\000\000\000' >> "$1"
  printf '\000\000\000\000' >> "$1"
  n=0
  while [ "$n" -lt 24 ]
  do
    printf '\021\042\063' >> "$1"
    n=$((n + 1))
  done
}
write_bmp "$dir/a.bmp"
write_bmp "$dir/b.bmp"
"$helper" "$dir/a.bmp" "$dir/b.bmp" --flip > "$dir/flip.out" 2>&1
rc=$?
if [ "$rc" -ne 2 ]
then
  echo "retroarch.compare.small_image: --flip on 8x3 exited $rc, want 2"
  cat "$dir/flip.out"
  fail=1
elif ! grep -Fq -- '--flip needs an image wider than 7 and taller than 3' "$dir/flip.out"
then
  echo "retroarch.compare.small_image: --flip did not name the small image"
  cat "$dir/flip.out"
  fail=1
fi
"$helper" "$dir/a.bmp" "$dir/b.bmp" > "$dir/plain.out" 2>&1
rc=$?
if [ "$rc" -ne 0 ]
then
  echo "retroarch.compare.small_image: the 8x3 pair without --flip exited $rc, want 0"
  cat "$dir/plain.out"
  fail=1
elif ! grep -Fq '8x3, every pixel equal' "$dir/plain.out"
then
  echo "retroarch.compare.small_image: the equal 8x3 pair did not print '8x3, every pixel equal'"
  cat "$dir/plain.out"
  fail=1
fi
[ "$fail" -ne 0 ] || echo "retroarch.compare.small_image: --flip refuses an 8x3 image, which compares equal without it"
exit "$fail"
]=])
file(CONFIGURE OUTPUT ${compare_small_dir}/run.sh CONTENT "${compare_small_run}" NEWLINE_STYLE UNIX @ONLY)
set(compare_small_script ${compare_small_dir}/run.sh)
