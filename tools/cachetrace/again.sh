#!/bin/sh
# Works out n64/code_usa.ld again (docs/06, "Placed from what really happens"): after changing the program, or merging.
#   sh tools/cachetrace/again.sh <where build.sh put cachetrace> <disc pack> <snapshot of level 1> <its recording>
# as make -C n64 takes them, absolute paths; the snapshot is the one of frame 14,820 of level1s.rec. N64_INST and PATH as for
# the ROM, and the PC's program (make) up to date. It looks at two seconds of level 1 and one each of level files 03, 04, 05, 0A, 10, 13, 1C,
# 20 and 27 (04 from frame 3,600: its slowest place), entered as tools/sweep.py does and played by tools/autoplay.py. Ten minutes; 1 GB of memory for place.
#
#   sh tools/cachetrace/again.sh <where> <disc pack> <region: usa1 or usa2> <snapshot> <recording> <frame>... [-- <snapshot> <recording> <frame>...]
# The same for the first two games, from a second of the console's time at each of those frames (multiples of 60).
set -e
tool=$(cd "$1" && pwd); pack=$2; snap=$3; rec=$4
cd "$(dirname "$0")/../.."
tmp=$PWD/build/cachetrace; mkdir -p "$tmp"
if [ "$3" = usa1 ] || [ "$3" = usa2 ]; then
  region=$3; shift 3; n=0; lists=
  build="REGION=$region BUILD_DIR=../build/n64$region"
  while [ $# -gt 0 ]; do
    snap=$1; rec=$2; shift 2
    make -C n64 -j3 LAYOUT=hand $build SNAPSHOT="$snap" REC="$rec" IMAGE="$pack" > "$tmp/make.txt" 2>&1 || { tail -30 "$tmp/make.txt"; exit 1; }
    while [ $# -gt 0 ] && [ "$1" != -- ]; do
      RUNS="$tmp/list$n" "$tool/cachetrace" n64/rewarped64.z64 "$tmp/report" "$1" $(($1 + 60)) > /dev/null
      lists="$lists list$n"; n=$((n + 1)); shift
    done
    [ "$1" != -- ] || shift
  done
  map=build/n64$region/rewarped64.map
  python3 -I tools/cachetrace/layout.py pieces $map > "$tmp/pieces"
  (cd "$tmp" && "$tool/place" pieces answer $lists && rm report $lists)
  python3 -I tools/cachetrace/layout.py order $map "$tmp/answer" > "$tmp/code_$region.ld"
  mv "$tmp/code_$region.ld" n64/code_$region.ld
  echo "n64/code_$region.ld written"
  exit
fi
rom() { make -C n64 -j3 LAYOUT=hand SNAPSHOT="$1" REC="$2" IMAGE="$pack" > "$tmp/make.txt" 2>&1 || { tail -30 "$tmp/make.txt"; exit 1; }; }
look() { RUNS="$tmp/$2" timeout 1200 "$tool/cachetrace" n64/rewarped64.z64 "$tmp/report" "$1" $(($1 + 60)) > /dev/null || { echo "again.sh: $2 stopped or never got to its frame"; exit 1; }; }
rom "$snap" "$rec"
look 14940 level1a; look 15180 level1b
python3 -I tools/autoplay.py "$tmp/auto.rec" 12000 1
exe=$(ls extracted/usa/SCUS_*)
for level in 03 04 05 0A 10 13 1B 1C 20 27; do
  from=6000; case $level in 04|1B) from=3600;; esac
  [ -f "$tmp/$level.snap" ] || R64_POKE=80014BC8,5,$level,1 R64_NATIVE=objects R64_NODRAW=1 R64_CD=direct R64_HW=direct R64_SNAPSHOT_OUT="$tmp/$level.snap" R64_SNAPSHOT_FRAME=$from build/pc/trace "$exe" "$pack" 999999 "$tmp/auto.rec" > /dev/null
  rom "$tmp/$level.snap" "$tmp/auto.rec"
  look $((from + 180)) "$level"
done
map=build/n64/rewarped64.map
python3 -I tools/cachetrace/layout.py pieces $map > "$tmp/pieces"
(cd "$tmp" && "$tool/place" pieces answer level1a level1b 03 04 05 0A 10 13 1B 1C 20 27 && rm report)
python3 -I tools/cachetrace/layout.py order $map "$tmp/answer" > "$tmp/code_usa.ld"
mv "$tmp/code_usa.ld" n64/code_usa.ld
rm -f "$tmp"/level1a "$tmp"/level1b "$tmp"/03 "$tmp"/04 "$tmp"/05 "$tmp"/0A "$tmp"/10 "$tmp"/13 "$tmp"/1B "$tmp"/1C "$tmp"/20 "$tmp"/27
echo "n64/code_usa.ld written: the next make -C n64 follows it"
