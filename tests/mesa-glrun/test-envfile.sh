#!/usr/bin/env bash
# Host-side tests for src/envfile.c. They exercise the fail-closed paths and
# the one success path; nothing here touches a console, the SDK or Mesa.
#
#   tests/mesa-glrun/test-envfile.sh
#
# Each case compiles envfile.c with the file path baked in and runs the host
# driver in test/test_envfile.c.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC="${CC:-cc}"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fails=0
pass() { printf 'PASS  %s\n' "$1"; }
fail() { printf 'FAIL  %s\n' "$1"; fails=$((fails + 1)); }

# build_case <name> <file>
build_case() {
  local name="$1" file="$2"
  # Compiled separately: -Dmain=envfile_main must reach envfile.c only, or
  # the driver's own main is renamed into a call to itself.
  "${CC}" -std=c11 -Wall -Wextra -Werror -O2 \
    -DENVFILE_HOST_TEST -DENVFILE_PATH="\"${file}\"" -Dmain=envfile_main \
    -c "${ROOT}/src/envfile.c" -o "${WORK}/${name}.envfile.o" \
    && "${CC}" -std=c11 -Wall -Wextra -Werror -O2 \
    -c "${ROOT}/test/test_envfile.c" -o "${WORK}/${name}.driver.o" \
    && "${CC}" -o "${WORK}/${name}" \
    "${WORK}/${name}.envfile.o" "${WORK}/${name}.driver.o" \
    || { echo "compile failed for ${name}" >&2; exit 2; }
}

# run_case <name> <file> <expect-ret> <expect-call:yes|no> <expect-arena> <expect-log>
run_case() {
  local name="$1" file="$2" want_ret="$3" want_call="$4" want_arena="$5" want_log="$6"
  local out rc got_ret got_arena got_log called="no"

  build_case "${name}" "${file}"
  out="$("${WORK}/${name}" 2>"${WORK}/${name}.err")"
  rc=$?
  [[ ${rc} -eq 0 ]] || { fail "${name}: driver exited ${rc}"; return; }

  grep -q '^GLRUN_CALLED$' <<<"${out}" && called="yes"
  got_ret="$(sed -n 's/^RET=\([0-9]*\).*/\1/p' <<<"${out}")"
  got_arena="$(sed -n 's/.* ARENA=\([^ ]*\).*/\1/p' <<<"${out}")"
  got_log="$(sed -n 's/.* LOG=\(.*\)$/\1/p' <<<"${out}")"

  if [[ "${got_ret}" != "${want_ret}" ]]; then
    fail "${name}: RET=${got_ret:-none}, want ${want_ret}"; return
  fi
  if [[ "${called}" != "${want_call}" ]]; then
    fail "${name}: glrun_main called=${called}, want ${want_call}"; return
  fi
  if [[ "${got_arena}" != "${want_arena}" ]]; then
    fail "${name}: ARENA=${got_arena:-none}, want ${want_arena}"; return
  fi
  if [[ "${got_log}" != "${want_log}" ]]; then
    fail "${name}: LOG=${got_log:-none}, want ${want_log}"; return
  fi
  pass "${name}"
}

run_case_err() {
  local name="$1" file="$2" want_err="$3"
  build_case "${name}" "${file}"
  local out rc
  out="$("${WORK}/${name}" 2>"${WORK}/${name}.err")"
  rc=$?
  [[ ${rc} -eq 0 ]] || { fail "${name}: driver exited ${rc}"; return; }
  grep -q '^GLRUN_CALLED$' <<<"${out}" && { fail "${name}: glrun_main was called"; return; }
  if grep -q -- "${want_err}" "${WORK}/${name}.err"; then
    pass "${name}"
  else
    fail "${name}: stderr has no '${want_err}'"
  fi
}

echo "== compile"
printf 'MESA_LOG_LEVEL=info\nORBIS_ARENA_MIB=256\n'                    > "${WORK}/good.txt"
printf 'MESA_LOG_LEVEL=info\n'                                        > "${WORK}/no-arena.txt"
printf 'ORBIS_ARENA_MIB=512\n'                                        > "${WORK}/wrong-arena.txt"
printf 'MESA_LOG_LEVEL\n'                                             > "${WORK}/malformed.txt"
printf 'ORBIS_ARENA_MIB=\n'                                           > "${WORK}/empty-arena.txt"
printf ' MESA_LOG_LEVEL = info \n ORBIS_ARENA_MIB = 256 \n'           > "${WORK}/spaces.txt"
printf '%0600d\nORBIS_ARENA_MIB=256\n' 0                              > "${WORK}/longline.txt"

echo "== fail-closed"
run_case missing        "${WORK}/does-not-exist.txt" 1 no  "(unset)" "(unset)"
run_case_err missing_err "${WORK}/does-not-exist.txt" "FAIL cannot open"
run_case no-arena        "${WORK}/no-arena.txt"       1 no  "(unset)" info
run_case_err no-arena_err "${WORK}/no-arena.txt" "ORBIS_ARENA_MIB is missing"
run_case wrong-arena     "${WORK}/wrong-arena.txt"    1 no  "(unset)" "(unset)"
run_case_err wrong-arena_err "${WORK}/wrong-arena.txt" "is not 256"
run_case malformed       "${WORK}/malformed.txt"      1 no  "(unset)" "(unset)"
run_case_err malformed_err "${WORK}/malformed.txt" "malformed line"
run_case empty-arena     "${WORK}/empty-arena.txt"    1 no  "(unset)" "(unset)"
run_case_err longline_err "${WORK}/longline.txt" "line too long"

echo "== success"
run_case good            "${WORK}/good.txt"           7 yes 256 info
run_case spaces          "${WORK}/spaces.txt"         7 yes 256 info
grep -q '^glrun-env: OK .*ORBIS_ARENA_MIB=256 verified - entering glrun_main$' \
  "${WORK}/good.err" && pass "good: OK diagnostic" || fail "good: no OK diagnostic"

echo "== precedence"
build_case precedence "${WORK}/good.txt"
out="$(ORBIS_ARENA_MIB=1024 "${WORK}/precedence" 2>"${WORK}/precedence.err")"
grep -q 'ARENA=256' <<<"${out}" \
  && pass "precedence: file value wins over a pre-set 1024" \
  || fail "precedence: pre-set value survived"

echo
if [[ ${fails} -ne 0 ]]; then
  echo "${fails} case(s) failed"
  exit 1
fi
echo "all cases passed"
