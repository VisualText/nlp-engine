#!/bin/bash
# compiled-check.sh: build test analyzers compiled and check each one
# against its interpreted run. Used by the Linux and macOS workflows; Windows
# has its own steps, built with cmake.
#
#   NLP=./bin/nlp LIBS=compile-libs ICU_INC=<dir> compiled-check.sh [<test>...]
#
# With no test named it runs every folder here that has a spec/analyzer.seq,
# JOBS at a time (default: one per processor), so a new test is covered without
# being listed anywhere. skipped() names the ones it can't compare, and
# differs() the ones known to differ; each says why.
#
# For each test: run it interpreted, generate its C++ (-COMPILEANA), build
# bin/run.so (Linux) or bin/run.dylib (macOS) against the packaged compile
# libraries, run it with -COMPILED, and require
#   - the compiled library really ran ("running compiled" in make_ana.log),
#   - the same output as the interpreted run, which must not be empty,
#   - expected.txt, where the test has one, for the interpreted run,
# plus the few checks some tests need (see extra()). Run from the repo root.
set -eo pipefail
: "${NLP:?set NLP to the nlp binary}" "${LIBS:?set LIBS to the compile-libs folder}" "${ICU_INC:?set ICU_INC to the ICU include folder}"
TESTS=.github/workflows/tests
ROOT=$(pwd)
if [ "$(uname)" = Darwin ]; then EXT=dylib; else EXT=so; fi
# macOS has no timeout(1); there a hung run is left to the job's own limit.
if command -v timeout > /dev/null; then LIMIT=(timeout 120); else LIMIT=(); fi

# Tests this script can't compare, and why.
skipped() {
  case $1 in
    call-analyzer-callee) echo "no input of its own; call-analyzer runs it" ;;
    dict-source) echo "checks parse trees written with -DICTSOURCE, not output" ;;
    fired-rule) echo "checks parse trees written with -DEV, not output" ;;
    fulldict-hang) echo "checks that loading ends; no input/text.txt" ;;
    morph-bad|morph-own) echo "has its own check.sh" ;;
    rule-debugger) echo "driven over a socket by drive.py" ;;
    run-limit) echo "never ends without -TIMELIMIT" ;;
    stdin-stream) echo "reads its inputs through -STDIN" ;;
    utf8-paths) echo "checks file names; no input/text.txt" ;;
  esac
}

# Tests whose compiled output is known to differ from the interpreted one, and
# how. They still run: one that stops differing fails until it is removed here.
differs() {
  case $1 in
    code-region-error) echo "an NLP++ error does not end the compiled @CODE region (#931)" ;;
    factorial|str-array) echo "a builtin that returns nothing prints 0 compiled" ;;
    shadowing) echo "compiled code calls the builtin, not the user function of the same name (#930)" ;;
    xstart-wildcard) echo "the compiled matcher gets _xSTART _xWILD wrong (#929)" ;;
  esac
}

# Every test, JOBS at a time, each in a process of its own.
if [ $# = 0 ]; then
  JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN)}
  LOGS=$(mktemp -d)
  trap 'rm -rf "$LOGS"' EXIT
  mkdir -p tmp   # nlp's own log folder, made here so the runs don't race to
  names=()
  for d in "$TESTS"/*/; do
    t=$(basename "$d")
    [ -f "$d/spec/analyzer.seq" ] || continue
    why=$(skipped "$t")
    if [ -n "$why" ]; then echo "[skipped $t] $why"; else names+=("$t"); fi
  done
  printf '%s\n' "${names[@]}" | LOGS=$LOGS SELF=$0 xargs -P "$JOBS" -n 1 bash -c \
    'bash "$SELF" "$1" > "$LOGS/$1.log" 2>&1 && touch "$LOGS/$1.ok" || true' _
  bad=0
  for t in "${names[@]}"; do
    why=$(differs "$t")
    if [ -z "$why" ] && [ -f "$LOGS/$t.ok" ]; then
      grep -a '^\[compiled ' "$LOGS/$t.log"
    elif [ -n "$why" ] && grep -aq '^FAIL.*compiled output differs from interpreted' "$LOGS/$t.log"; then
      echo "[known difference $t] $why"
    else
      bad=$((bad + 1))
      echo "----- $t"; tail -n 40 "$LOGS/$t.log"
      if [ -n "$why" ] && [ -f "$LOGS/$t.ok" ]; then
        echo "FAIL($t): no longer differs; remove it from differs() in $0"
      else
        echo "FAIL($t)"
      fi
    fi
  done
  echo "${#names[@]} tests run interpreted and compiled, $bad failed"
  [ $bad = 0 ]
  exit
fi

build() {
  local FIX=$1
  local flags=(-std=c++17 -O1 -fPIC -shared -w -DLINUX
    -include "$TESTS/compiled-bridge/StdAfx.h"
    -I"$FIX" -I"$FIX/run" -I"$LIBS/include" -I"$LIBS/include/Api" -I"$LIBS/include/Api/lite" -I"$LIBS/include/cs" -I"$ICU_INC")
  if [ $EXT = dylib ]; then
    # ld64 resolves symbols across static archives in any order, and refuses
    # undefined symbols in a dylib by default, as -z defs does below.
    clang++ "${flags[@]}" "$FIX"/run/*.cpp -o "$FIX/bin/run.dylib" "$LIBS"/lib/*.a
  else
    g++ "${flags[@]}" "$FIX"/run/*.cpp -o "$FIX/bin/run.so" \
      -Wl,-z,defs -Wl,--start-group "$LIBS"/lib/*.a -Wl,--end-group -ldl -lpthread
  fi
}

# The text a run wrote: every .txt file in its log folder, in name order, but
# not retext.txt, the CML tokenizer's own copy of the text it read. A
# test that writes none is judged by what it prints instead.
output() {
  local FIX=$1 out=$2
  local f
  for f in "$FIX"/input/text.txt_log/*.txt; do
    case $f in */retext.txt) continue ;; esac
    [ ! -f "$f" ] || cat "$f"
  done | tr -d '\r' > "$out"
  [ -s "$out" ] || grep -avE '^\[' "$FIX.stdout" | tr -d '\r' > "$out" || true
}

run() {
  local FIX=$1; shift
  rm -rf "$FIX/logs" "$FIX/input/text.txt_log" "$FIX/output"
  mkdir -p "$FIX/logs"
  # An absolute -ANA: long-strings opens a /-led path, which must land there.
  "${LIMIT[@]}" "$NLP" "$@" -ANA "$ROOT/$FIX" -WORK ./ "$FIX/input/text.txt" > "$FIX.stdout"
}

extra() {
  local t=$1 FIX=$2 mode=$3
  case $t in
    long-strings)
      grep -q 'written by absolute path' "$FIX/logs/absolute.txt" \
        || { echo "FAIL($t, $mode): openfile with a /-led path wrote nothing"; exit 1; }
      grep -q 'written by relative path' "$FIX/input/text.txt_log/relative.txt" \
        || { echo "FAIL($t, $mode): openfile with a relative path wrote nothing"; exit 1; } ;;
    short-circuit)
      if grep -rq "Bad semantic arg" "$FIX/input/text.txt_log" "$FIX/logs"; then
        echo "FAIL($t, $mode): a guarded call ran on an empty value"; exit 1
      fi ;;
  esac
}

for t in "$@"; do
  FIX=$TESTS/$t
  rm -rf "$FIX/run" "$FIX/bin" "$FIX/logs/absolute.txt"
  run "$FIX"
  output "$FIX" "$t-interpreted.txt"
  if [ ! -s "$t-interpreted.txt" ]; then
    echo "FAIL($t): the interpreted run wrote nothing"; cat "$FIX.stdout"; exit 1
  fi
  if [ -f "$FIX/expected.txt" ] && ! diff <(tr -d '\r' < "$FIX/expected.txt") "$t-interpreted.txt"; then
    echo "FAIL($t): interpreted output differs from expected.txt"; exit 1
  fi
  extra "$t" "$FIX" interpreted

  "$NLP" -COMPILEANA -ANA "$FIX" -WORK ./ "$FIX/input/text.txt" > "$FIX.gen"
  [ "$t" != zone-mode ] || grep -q "Arun::zones" "$FIX/run/analyzer.cpp" \
    || { echo "FAIL($t): the generated code does not run zones"; exit 1; }
  mkdir -p "$FIX/bin"
  build "$FIX"

  rm -f "$FIX/logs/absolute.txt"
  run "$FIX" -COMPILED
  if ! grep -q "running compiled" "$FIX/logs/make_ana.log"; then
    echo "FAIL($t): the compiled analyzer did not load:"; cat "$FIX/logs/make_ana.log"; exit 1
  fi
  output "$FIX" "$t-compiled.txt"
  if ! diff "$t-interpreted.txt" "$t-compiled.txt"; then
    echo "FAIL($t): compiled output differs from interpreted"; exit 1
  fi
  extra "$t" "$FIX" compiled

  # #825: a library that exists but won't load fails the run; it does not
  # quietly fall back to the interpreter.
  if [ "$t" = compiled-operands ]; then
    echo "not a library" > "$FIX/bin/run.$EXT"
    if "$NLP" -COMPILED -ANA "$FIX" -WORK ./ "$FIX/input/text.txt" > /dev/null 2>&1; then
      echo "FAIL($t): -COMPILED with a corrupt bin/run.$EXT exited 0"; exit 1
    fi
  fi

  rm -rf "$FIX/run" "$FIX/bin" "$FIX.stdout" "$FIX.gen" "$t-interpreted.txt" "$t-compiled.txt"
  echo "[compiled $t] same output interpreted and compiled ($(uname -s) $(uname -m))"
done
