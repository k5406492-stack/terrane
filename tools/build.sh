#!/bin/bash
# Build everything and run the engine tests. Run in Ubuntu: wsl -d Ubuntu -- bash -l tools/build.sh
set -e
cd "$(dirname "$0")/.."
make -s -j16 all pc bench build/test_engine 2>&1 | grep -vE "^(mkdir|rm )" || true
for f in build/terrane.tns build/terrane_hello.tns build/terrane_pc build/shot build/bench build/test_engine; do
  [ -f $f ] || { echo "MISSING $f"; exit 1; }
done
ls -l build/terrane.tns build/terrane_hello.tns | awk '{print $5, $9}'
printf 'terrane.tns starts with: '; head -c 4 build/terrane.tns | od -An -c
echo "--- tests"
mkdir -p build/test_tmp
# every group of tests side by side; what they print, in order, then the total
n=$(./build/test_engine groups)
pids=()
for i in $(seq 0 $((n - 1))); do
  ./build/test_engine $i > build/test_tmp/group$i.txt 2>&1 & pids+=($!)
done
bad=0
for i in $(seq 0 $((n - 1))); do
  wait ${pids[$i]} || bad=1
  cat build/test_tmp/group$i.txt
done
awk '/ checks, [0-9]+ failed$/ {c += $1; f += $3} END {print "all: " c " checks, " f " failed"}' build/test_tmp/group?.txt
exit $bad
