# Fault prevented: a classifier that writes a Game Gear line into a Master System row, an audio or RAM row that receives
# picture evidence, a divergence that reaches no section or the wrong one, and an unreadable report that turns the queue red.
# The ledger and the report are stand-ins built here; the classifier and the shared parser are the repository files.
file(MAKE_DIRECTORY "${OUT}")
set(ENV{COMPAT_REASONS} "${ROOT}/tests/compat/reasons.txt")
set(ENV{COMPAT_CATALOG} "${ROOT}/tests/compat/catalog.tsv")

set(header "id,title,machine,region,tv,mapper,predicate,status,evidence,date\n")
set(empty "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855")
set(rev "0123456789012345678901234567890123456789")
set(digest "6d28fda91027e139c37717ca73ad48e1f120f1d42eb33b1e029b3fc09f5a50d5")
set(cfg_ms "cfg:video=sms;fm=off;port1=pad;port2=pad;script=none;sha256=${empty}/")
set(cfg_gg "cfg:video=gg;fm=off;port1=pad;port2=pad;script=none;sha256=${empty}/")
set(ledger "${OUT}/ledger.csv")
# The rows are in the parser's sorted key order, so an unchanged ledger prints
# byte for byte and a changed one differs only in its evidence.
file(WRITE "${ledger}" "${header}"
  "fixture/boot_to_play,boot_to_play,gg,export,ntsc,none,${cfg_gg}frame@14=${digest},pass,core=${rev},2026-10-20\n"
  "fixture/boot_to_play,boot_to_play,sms,export,ntsc,none,${cfg_ms}frame@14=${digest},pass,core=${rev},2026-10-20\n"
  "fixture/boot_to_play,boot_to_play,sms,export,ntsc,none,${cfg_ms}ram@14:$C200=00,pass,core=${rev},2026-10-20\n"
  "fixture/psg_sweep,psg_sweep,sms,export,ntsc,none,${cfg_ms}audio@300=${digest},pass,core=${rev},2026-10-20\n"
  "fixture/vdp_lines_192,vdp_lines_192,sms,export,ntsc,none,${cfg_ms}boots@20,pass,core=${rev},2026-10-20\n")

# The classifier resolves the shared parser from its own directory, so a copy
# beside it is the one it reads; the WRONG switch removes the machine from both
# the delta key and the row key, so a Game Gear line can reach the SMS row.
set(bin "${OUT}/bin")
file(MAKE_DIRECTORY "${bin}")
file(COPY "${ROOT}/scripts/oracle-classify.sh" DESTINATION "${bin}")
if(WRONG)
  file(READ "${ROOT}/scripts/compat-common.sh" original)
  string(REPLACE "\"|\" a[2] \"|\"" "\"|\"" mutated "${original}")
  string(REPLACE "\"|\" f[3] \"|\"" "\"|\"" mutated "${mutated}")
  if(mutated STREQUAL original)
    message(FATAL_ERROR "compat.oracle: the machine key was not found to remove")
  endif()
  file(WRITE "${bin}/compat-common.sh" "${mutated}")
else()
  file(COPY "${ROOT}/scripts/compat-common.sh" DESTINATION "${bin}")
endif()
set(classify "${bin}/oracle-classify.sh")

function(classify_run form report out err)
  if(form STREQUAL "")
    execute_process(COMMAND sh "${classify}" "${ledger}" "${report}"
      RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE errors)
  else()
    execute_process(COMMAND sh "${classify}" "${form}" "${ledger}" "${report}"
      RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE errors)
  endif()
  set(rc "${rc}" PARENT_SCOPE)
  set(${out} "${text}" PARENT_SCOPE)
  set(${err} "${errors}" PARENT_SCOPE)
endfunction()
function(expect_ok name rc)
  if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "compat.oracle: ${name}: exit ${rc}")
  endif()
endfunction()
function(expect_match name text regex)
  if(NOT text MATCHES "${regex}")
    message(FATAL_ERROR "compat.oracle: ${name}: expected a match for ${regex}\n${text}")
  endif()
endfunction()
function(expect_no_match name text regex)
  if(text MATCHES "${regex}")
    message(FATAL_ERROR "compat.oracle: ${name}: unexpected match for ${regex}\n${text}")
  endif()
endfunction()
function(expect_same name text path)
  execute_process(COMMAND sh "${ROOT}/scripts/compat-common.sh" normalize "${path}"
    RESULT_VARIABLE nrc OUTPUT_VARIABLE want ERROR_VARIABLE nerr)
  if(NOT nrc STREQUAL "0")
    message(FATAL_ERROR "compat.oracle: ${name}: cannot normalize ${path}: ${nerr}")
  endif()
  file(WRITE "${OUT}/compare.txt" "${text}")
  file(WRITE "${OUT}/want.txt" "${want}")
  execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files "${OUT}/compare.txt" "${OUT}/want.txt" RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "compat.oracle: ${name}: output differs from the normalized ${path}")
  endif()
endfunction()
function(expect_one name text token)
  string(REGEX MATCHALL "${token}" hits "${text}")
  list(LENGTH hits count)
  if(NOT count EQUAL 1)
    message(FATAL_ERROR "compat.oracle: ${name}: ${token} appears ${count} times, not once\n${text}")
  endif()
endfunction()

set(report "${OUT}/report.txt")

if(WRONG)
  # The mutation must make the Game Gear line reach the Master System frame row;
  # the control's regex names the rule this proves is load-bearing. The ledger
  # has no Game Gear row, so the only row the mutated key can reach is the SMS one.
  set(wrong_ledger "${OUT}/wrong.csv")
  file(WRITE "${wrong_ledger}" "${header}"
    "fixture/boot_to_play,boot_to_play,sms,export,ntsc,none,${cfg_ms}frame@14=${digest},pass,core=${rev},2026-10-20\n"
    "fixture/boot_to_play,boot_to_play,sms,export,ntsc,none,${cfg_ms}ram@14:$C200=00,pass,core=${rev},2026-10-20\n"
    "fixture/psg_sweep,psg_sweep,sms,export,ntsc,none,${cfg_ms}audio@300=${digest},pass,core=${rev},2026-10-20\n"
    "fixture/vdp_lines_192,vdp_lines_192,sms,export,ntsc,none,${cfg_ms}boots@20,pass,core=${rev},2026-10-20\n")
  set(ledger "${wrong_ledger}")
  file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=gg region=export tv=ntsc frame=60 reference=gamegear reference_region=export device=cart class=picture result=match\n")
  classify_run("" "${report}" out err)
  if(NOT out MATCHES "\"sms\",\"export\",\"ntsc\",\"none\",\"[^\"]*frame@14=[0-9a-f]+\",\"pass\",\"core=[0-9a-f]+ oracle=")
    message(FATAL_ERROR "compat.oracle: the mutation did not reach the Master System row")
  endif()
  message(FATAL_ERROR "compat.oracle: the machine match is load-bearing: a Game Gear line reached the Master System row")
endif()

# An agree appends oracle=mame:agree@60 to the boot_to_play SMS frame row only.
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match\n")
classify_run("" "${report}" out err)
expect_ok(agree "${rc}")
expect_match(agree "${out}" "\"fixture/boot_to_play\",\"boot_to_play\",\"sms\",\"export\",\"ntsc\",\"none\",\"[^\"]*frame@14=[0-9a-f]+\",\"pass\",\"core=[0-9a-f]+ oracle=mame:agree@60\"")
expect_one(agree "${out}" "oracle=")
string(REGEX MATCH "ram@14[^\n]*" ramline "${out}")
expect_no_match(agree "${ramline}" "oracle=")
string(REGEX MATCH "audio@300[^\n]*" audioline "${out}")
expect_no_match(agree "${audioline}" "oracle=")

# A diff appends diverge and the issue body names the first dot and the class.
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=diff first=13,0 detail=first difference at 13,0: palette entry 0\n")
classify_run("" "${report}" out err)
expect_ok(diverge "${rc}")
expect_match(diverge "${out}" "oracle=mame:diverge@60")
classify_run("--issue" "${report}" body err)
expect_ok(issue "${rc}")
expect_match(issue "${body}" "## Divergences")
string(REGEX MATCH "## Divergences([^#]*)" div "${body}")
expect_match(issue "${div}" "fixture=boot_to_play")
expect_match(issue "${div}" "machine=sms")
expect_match(issue "${div}" "profile=export/ntsc")
expect_match(issue "${div}" "frame=60")
expect_match(issue "${div}" "class=picture")
expect_match(issue "${div}" "first=13,0")
expect_no_match(issue "${body}" "detail=")

# A Game Gear line for the same stem leaves the Master System rows untouched.
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=gg region=export tv=ntsc frame=60 reference=gamegear reference_region=export device=cart class=picture result=match\n")
classify_run("" "${report}" out err)
expect_ok(gg "${rc}")
expect_one(gg "${out}" "oracle=")
expect_match(gg "${out}" "\"fixture/boot_to_play\",\"boot_to_play\",\"gg\",\"export\",\"ntsc\",\"none\",\"[^\"]*frame@14=[0-9a-f]+\",\"pass\",\"core=[0-9a-f]+ oracle=mame:agree@60\"")
expect_no_match(gg "${out}" "\"sms\",\"export\",\"ntsc\",\"none\",\"[^\"]*frame@14=[0-9a-f]+\",\"pass\",\"core=[0-9a-f]+ oracle=")

# Two lanes for one row append in a fixed lane order (mame, then gpgx), so the
# candidate ledger is reproducible across awk builds whatever the report order.
file(WRITE "${report}" "lane=gpgx fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=gpgx reference_region=export device=cart class=picture result=diff first=3,4\nlane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match\n")
classify_run("" "${report}" out err)
expect_ok(order "${rc}")
expect_match(order "${out}" "oracle=mame:agree@60 oracle=gpgx:diverge@60")

# The video mode distinguishes a Game Gear row in SMS video from a native GG
# row, so a divergence cannot be mis-attributed to the wrong profile.
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=gg video=sms region=export tv=ntsc frame=60 reference=gamegear reference_region=export device=cart class=picture result=diff first=1,2\n")
classify_run("--issue" "${report}" body err)
expect_ok(video "${rc}")
string(REGEX MATCH "## Divergences([^#]*)" div "${body}")
expect_match(video "${div}" "machine=gg video=sms")

# An audio row and a fixture with no row change nothing and are named on stderr.
file(WRITE "${report}" "lane=mame fixture=psg_sweep machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match\nlane=mame fixture=legacy_modes machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match\n")
classify_run("" "${report}" out err)
expect_ok(audio "${rc}")
expect_match(audio "${err}" "not a picture row for fixture/psg_sweep")
expect_match(audio "${err}" "no picture row for fixture/legacy_modes")
expect_same(audio "${out}" "${ledger}")

# A dead lane's fallback line follows the report grammar, so the issue still
# names it: the per-lane counts list MAME and the soft section carries it.
file(WRITE "${report}" "lane=mame fixture=all machine=all video=all region=all tv=all frame=60 reference=sg1000m3-mark3 reference_region=japan device=none class=matrix result=soft reason=no-mame-wrapper\nlane=gpgx fixture=all machine=all video=all region=all tv=all frame=60 reference=gpgx reference_region=all device=none class=matrix result=soft reason=no-report\n")
classify_run("--issue" "${report}" body err)
expect_ok(deadlane "${rc}")
expect_match(deadlane "${body}" "- mame: 0 match, 0 diff, 1 not compared")
expect_match(deadlane "${body}" "- lane=mame fixture=all machine=all")

# A GPGX-only difference is corroboration, never a divergence, whether MAME
# agreed, was soft, errored or is absent.
foreach(mame IN ITEMS match soft error absent)
  set(line "lane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture")
  if(mame STREQUAL "match")
    string(APPEND line " result=match")
  elseif(mame STREQUAL "soft")
    string(APPEND line " result=soft reason=no-mame")
  elseif(mame STREQUAL "error")
    string(APPEND line " result=error reason=comparator")
  else()
    set(line "")
  endif()
  file(WRITE "${report}" "${line}\nlane=gpgx fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=gpgx reference_region=export device=cart class=picture result=diff first=3,4\n")
  classify_run("--issue" "${report}" body err)
  expect_ok(corroboration "${rc}")
  string(REGEX MATCH "## Divergences([^#]*)" div "${body}")
  expect_no_match(corroboration "${div}" "fixture=boot_to_play")
  string(REGEX MATCH "## Corroboration \\(GPGX only([^#]*)" cor "${body}")
  expect_match(corroboration "${cor}" "fixture=boot_to_play")
endforeach()

# Both lanes differing is one divergence entry naming both lanes.
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=diff first=13,0\nlane=gpgx fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=gpgx reference_region=export device=cart class=picture result=diff first=3,4\n")
classify_run("--issue" "${report}" body err)
expect_ok(both "${rc}")
string(REGEX MATCH "## Divergences([^#]*)" div "${body}")
expect_match(both "${div}" "lanes=mame,gpgx")
string(REGEX MATCHALL "fixture=boot_to_play" hits "${div}")
list(LENGTH hits count)
if(NOT count EQUAL 1)
  message(FATAL_ERROR "compat.oracle: both lanes differing must appear once, not ${count} times")
endif()

# A diagnostic difference is not a picture claim.
file(WRITE "${report}" "lane=mame fixture=hello machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=diagnostic result=diff first=5,6\n")
classify_run("--issue" "${report}" body err)
expect_ok(diagnostic "${rc}")
string(REGEX MATCH "## Divergences([^#]*)" div "${body}")
expect_no_match(diagnostic "${div}" "fixture=hello")
string(REGEX MATCH "## Not a picture claim([^#]*)" npc "${body}")
expect_match(diagnostic "${npc}" "fixture=hello")

# A failing binary-oracle cross-check is visible and never a divergence.
file(WRITE "${report}" "lane=flubba fixture=flubba_vdptest machine=sms region=export tv=ntsc frame=300 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=diff first=1,2\n")
classify_run("--issue" "${report}" body err)
expect_ok(flubba "${rc}")
string(REGEX MATCH "## Divergences([^#]*)" div "${body}")
expect_no_match(flubba "${div}" "flubba_vdptest")
string(REGEX MATCH "## Binary oracle \\(FluBBa\\)([^#]*)" fb "${body}")
expect_match(flubba "${fb}" "flubba_vdptest")

# An absent report makes the issue body empty; an unreadable line is named and
# leaves the ledger unchanged.
classify_run("--issue" "${OUT}/absent.txt" body err)
expect_ok(absent "${rc}")
if(NOT body STREQUAL "")
  message(FATAL_ERROR "compat.oracle: an absent report must print no issue body: ${body}")
endif()
expect_match(absent "${err}" "no readable report")
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 class=picture\n")
classify_run("" "${report}" out err)
expect_ok(noresult "${rc}")
expect_match(noresult "${err}" "names no result")
expect_same(noresult "${out}" "${ledger}")

# The same report run twice produces the ledger once.
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match\n")
classify_run("" "${report}" once err)
expect_ok(twice "${rc}")
file(WRITE "${OUT}/once.csv" "${once}")
set(ledger "${OUT}/once.csv")
classify_run("" "${report}" twice_out err)
expect_ok(twice "${rc}")
expect_same(twice "${twice_out}" "${OUT}/once.csv")

# An existing malformed suffix for the same lane is replaced, not doubled.
set(malformed "${OUT}/malformed.csv")
file(WRITE "${malformed}" "${header}"
  "fixture/boot_to_play,boot_to_play,sms,export,ntsc,none,${cfg_ms}frame@14=${digest},pass,core=${rev} oracle=mame:agree@abc,2026-10-20\n"
  "fixture/boot_to_play,boot_to_play,gg,export,ntsc,none,${cfg_gg}frame@14=${digest},pass,core=${rev},2026-10-20\n")
set(ledger "${malformed}")
classify_run("" "${report}" out err)
expect_ok(malformed "${rc}")
expect_match(malformed "${out}" "oracle=mame:agree@60")
expect_no_match(malformed "${out}" "@abc")
expect_one(malformed "${out}" "oracle=mame:")

# A raw wine-note line carrying report tokens is not a report line: the parser
# reads only a line that starts with lane=, so unsanitised stderr cannot forge
# ledger evidence or a public divergence.
file(WRITE "${report}" "wine-note: some stderr fixture=boot_to_play lane=mame machine=sms region=export tv=ntsc frame=60 class=picture result=diff first=1,2\n")
classify_run("" "${report}" out err)
expect_ok(forged "${rc}")
expect_same(forged "${out}" "${ledger}")
classify_run("--issue" "${report}" body err)
expect_ok(forged_issue "${rc}")
expect_no_match(forged_issue "${body}" "fixture=boot_to_play")

# An unjudged row keeps `no owner dump` and gains no oracle suffix.
set(unjudged "${OUT}/unjudged.csv")
file(WRITE "${unjudged}" "${header}"
  "fixture/boot_to_play,boot_to_play,sms,export,ntsc,none,${cfg_ms}frame@14=${digest},unknown,no owner dump,2026-10-20\n")
set(ledger "${unjudged}")
file(WRITE "${report}" "lane=mame fixture=boot_to_play machine=sms region=export tv=ntsc frame=60 reference=sg1000m3-mark3 reference_region=japan device=cart class=picture result=match\n")
classify_run("" "${report}" out err)
expect_ok(unjudged "${rc}")
expect_match(unjudged "${err}" "unjudged picture row for fixture/boot_to_play")
expect_no_match(unjudged "${out}" "oracle=")
expect_same(unjudged "${out}" "${unjudged}")

message(STATUS "compat.oracle: agree, diverge, collision, audio refusal, corroboration, both-lane, diagnostic, binary-oracle, unreadable and idempotence controls passed")
