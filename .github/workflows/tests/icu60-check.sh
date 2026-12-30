#!/bin/bash
# icu60-check.sh: build the engine the way the Linux Python wheels do, in a
# manylinux image with that system's ICU (60), and run the tests for text
# outside ASCII. The other builds use a much newer ICU from vcpkg, so an ICU
# name that 60 lacks used to show only after a release was tagged (#914).
#
#   docker run --rm -v "$PWD:/src:ro" quay.io/pypa/manylinux_2_28_x86_64 \
#     bash /src/.github/workflows/tests/icu60-check.sh
set -eo pipefail
yum install -y -q libicu-devel
rpm -q libicu-devel
# A copy, so nothing is written to the mounted repo.
mkdir /work
tar -C /src --exclude=./vcpkg --exclude=./analyzers --exclude=./.git --exclude=./build -cf - . | tar -C /work -xf -
cd /work
cmake -S . -B wheel-build -DCMAKE_BUILD_TYPE=Release
cmake --build wheel-build -j "$(nproc)"
./bin/nlp --version

for t in non-ascii combining-marks all-alphabets cml-alphabets; do
  FIX=.github/workflows/tests/$t
  mkdir -p "$FIX/logs"
  timeout 120 ./bin/nlp -ANA "$FIX" -WORK ./ "$FIX/input/text.txt" > /dev/null
  if ! diff <(tr -d '\r' < "$FIX/expected.txt") <(tr -d '\r' < "$FIX/input/text.txt_log/out.txt"); then
    echo "FAIL($t): output with ICU 60 differs from expected"; exit 1
  fi
  echo "[$t] output as expected with ICU 60"
done
