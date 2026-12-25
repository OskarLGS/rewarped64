#!/bin/sh
# Every function by hand compared with the original (R64_NATIVE=check) in all the USA disc's level files, from the snapshots of
# tools/bench.sh (build/bench/<level>-6000.snap), 2,500 frames of the automatic player in each:
#   sh tools/natives_levels.sh [how many at a time, 3]
# The recording of tools/verify.sh goes through one level: what only others call is wrong in silence (a camera and a sound on
# 25-12-2026). An hour or two: once, after joining a batch. Prints what differs and what would stop the N64; nothing: all well.
cd "$(dirname "$0")/.." || exit 1
o=build/natives; rm -rf $o; mkdir -p $o; cp build/pc/trace $o/trace || exit 1
[ -f build/bench/auto.rec ] || python3 -I tools/autoplay.py build/bench/auto.rec 12000 1
head -c 17000 build/bench/auto.rec > $o/rec
ls build/bench | sed -n 's/^\(..\)-6000.snap$/\1/p' | xargs -P "${1:-3}" -I{} sh -c 'R64_NATIVE=check R64_HW=direct R64_CD=direct R64_SNAPSHOT_IN=build/bench/{}-6000.snap timeout 3600 '$o'/trace extracted/usa/SCUS_942.44 build/usa/nodemo.pack 999999 '$o'/rec > '$o'/{}.log 2>&1'
echo "functions by hand: $(ls $o/*.log | wc -l) level files, $(grep -la '^state' $o/*.log | wc -l) to the end"
grep -aE '^native.* different' $o/*.log | grep -v ' 0 different' | cut -c1-170
grep -aE 'would stop the N64: [0-9A-F]{8}' $o/*.log | cut -c1-170
