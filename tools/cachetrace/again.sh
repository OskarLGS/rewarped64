#!/bin/sh
# Works out n64/code_usa.ld again (docs/06, "Placed from what really happens"): after changing the program, or merging.
#   sh tools/cachetrace/again.sh <where build.sh put cachetrace> <disc pack> <snapshot of level 1> <its recording>
# as make -C n64 takes them, absolute paths; the snapshot is the one of frame 14,820 of level1s.rec. N64_INST and PATH as for
# the ROM, and the PC's program (make) up to date. It looks at two seconds of level 1 and at the ones in the list below, entered as
# tools/sweep.py does and played by tools/autoplay.py. Fifteen minutes; 1 GB of memory for place.
#
#   sh tools/cachetrace/again.sh <where> <disc pack> <region: usa1, usa2, eur or jpn> <snapshot> <recording> <frame>... [-- <snapshot> <recording> <frame>...]
# The same for the first two games and the other two discs of the third ("" for a snapshot: from power-on), from a second of the console's time at each of those frames (multiples of 60).
set -e
tool=$(cd "$1" && pwd); pack=$2; snap=$3; rec=$4
cd "$(dirname "$0")/../.."
tmp=$PWD/build/cachetrace; mkdir -p "$tmp"
case $3 in usa1|usa2|eur|jpn)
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
  exit;;
esac
rom() { make -C n64 -j3 LAYOUT=hand SNAPSHOT="$1" REC="$2" IMAGE="$pack" > "$tmp/make.txt" 2>&1 || { tail -30 "$tmp/make.txt"; exit 1; }; }
look() { RUNS="$tmp/$2" timeout 1200 "$tool/cachetrace" n64/rewarped64.z64 "$tmp/report" "$1" $(($1 + 60)) > /dev/null || { echo "again.sh: $2 stopped or never got to its frame"; exit 1; }; }
rom "$snap" "$rec"
look 14940 level1a; look 15180 level1b
exe=$(ls extracted/usa/SCUS_*)
# Level file, the automatic player's run (its seed), the frame of the snapshot, frames until the second that is looked at. The last
# four are the heaviest found (docs/06, "The heaviest moments").
seen=
while read -r level seed from on <&3; do
  name=$level-$seed-$from; seen="$seen $name"
  [ -f "$tmp/auto$seed.rec" ] || python3 -I tools/autoplay.py "$tmp/auto$seed.rec" 12000 "$seed"
  [ -f "$tmp/$name.snap" ] || R64_POKE=80014BC8,5,$level,1 R64_NATIVE=objects R64_NODRAW=1 R64_CD=direct R64_HW=direct R64_SNAPSHOT_OUT="$tmp/$name.snap" R64_SNAPSHOT_FRAME=$from build/pc/trace "$exe" "$pack" 999999 "$tmp/auto$seed.rec" > /dev/null
  rom "$tmp/$name.snap" "$tmp/auto$seed.rec"
  look $((from + on)) "$name"
done 3<< END
03 1 6000 180
04 1 3600 180
05 1 6000 180
0A 1 6000 180
10 1 6000 180
13 1 6000 180
1B 1 3600 180
1C 1 6000 180
20 1 6000 180
27 1 6000 180
13 1 9960 60
27 1 7140 60
1C 1 11520 60
04 2 2400 120
END
map=build/n64/rewarped64.map
python3 -I tools/cachetrace/layout.py pieces $map > "$tmp/pieces"
(cd "$tmp" && "$tool/place" pieces answer level1a level1b $seen && rm report)
python3 -I tools/cachetrace/layout.py order $map "$tmp/answer" > "$tmp/code_usa.ld"
mv "$tmp/code_usa.ld" n64/code_usa.ld
(cd "$tmp" && rm -f level1a level1b $seen)
echo "n64/code_usa.ld written: the next make -C n64 follows it"
