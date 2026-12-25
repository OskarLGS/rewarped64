#!/bin/sh
# Times moments of the USA disc's levels on the console, all at once, after one build:
#   sh tools/bench.sh 10 10:9000 03 play      level files (hexadecimal) from a frame (6000 if none); play: level1s.rec, from 14,820
#   PROF=1 sh tools/bench.sh 10               and where one second of each went: build/bench/<moment>.prof (tools/cachetrace/misses.py)
# One line per moment: mean, worst second, what the drawing chip would take on a console (docs/06, "And the chip that paints"), memory left, change since the last run with SAVE=1. BAD: the program stopped; its log says where.
# PACK=<file>: with that pack instead of build/usa/quick.pack. Snapshots are made once and kept in build/bench. Wants N64_INST and CT, the cachetrace program (tools/cachetrace/build.sh).
cd "$(dirname "$0")/.." || exit 1
[ -f build/tools.env ] && . build/tools.env # this machine's N64_INST and CT, if written there
[ -n "$N64_INST" ] && [ -x "$CT" ] || { echo "bench.sh: N64_INST and CT, here or in build/tools.env"; exit 1; }
b=$PWD/build/bench; mkdir -p "$b"; PATH=$N64_INST/bin:$PATH; pack=${PACK:-$PWD/build/usa/quick.pack}; jobs=$(nproc)
[ -f "$b/auto.rec" ] || python3 -I tools/autoplay.py "$b/auto.rec" 12000 1
[ -x build/pc/trace ] || make -j"$jobs" > "$b/make.log" 2>&1 || exit 1
names=
for m in "$@"; do
  l=${m%:*}; f=${m#*:}; [ "$f" = "$m" ] && f=6000; [ "$l" = play ] && f=14820
  names="$names $l-$f"
  if [ "$l" = play ]; then cp build/usa/frame14820-n64.snap "$b/play-$f.snap"
  elif [ ! -f "$b/$l-$f.snap" ]; then R64_POKE=80014BC8,5,$l,1 R64_NATIVE=objects R64_NODRAW=1 R64_CD=direct R64_HW=direct R64_SNAPSHOT_OUT="$b/$l-$f.snap" \
    R64_SNAPSHOT_FRAME=$f build/pc/trace extracted/usa/SCUS_942.44 "$pack" 999999 "$b/auto.rec" > /dev/null & fi
done
wait
for n in $names; do
  rec=$b/auto.rec; case $n in play*) rec=$PWD/build/level1s.rec;; esac
  make -C n64 -j"$jobs" SNAPSHOT="$b/$n.snap" REC="$rec" IMAGE="$pack" EXTRA="$EXTRA" > "$b/make.log" 2>&1 || { grep -E 'error|Error' "$b/make.log" | head; exit 1; }
  mv n64/rewarped64.z64 "$b/$n.z64"
done
[ -z "$PROF" ] || mips64-elf-nm -n build/n64/rewarped64.elf > "$b/syms"
for n in $names; do echo "$n"; done | xargs -P "$jobs" -I{} sh -c '
  n={}; f=${n#*-}; b='"$b"'; timeout 1500 "$CT" $b/$n.z64 - $((f + 60)) $((f + 480)) > $b/$n.log 2>&1
  [ -z "$PROF" ] || { timeout 1500 "$CT" $b/$n.z64 $b/$n.report $((f + ${PROF_AT:-240})) $((f + ${PROF_AT:-240} + 60)) > /dev/null 2>&1; python3 -I tools/cachetrace/misses.py $b/$n.report $b/syms 60 > $b/$n.prof; rm -f $b/$n.report; }
  rm -f $b/$n.z64'
for n in $names; do
  if grep -aq '^FATAL' "$b/$n.log"; then echo "BAD  $n: $(grep -a '^FATAL' "$b/$n.log" | head -1)"; continue; fi
  if grep -aq 'CPU EXCEPTION' "$b/$n.log"; then echo "BAD  $n: $(grep -a 'exception at' "$b/$n.log" | head -1), $(grep -a -A2 Backtrace "$b/$n.log" | sed -n 2,3p | tr -s ' \n' ' ')"; continue; fi
  now=$(awk -v s="${n#*-}" '/ms for 60/&&$2+0>s+60{t+=$3;c++;if($3>w)w=$3}END{if(c)printf "%.0f %d",t/c,w}' "$b/$n.log")
  chip=$(awk -v s="${n#*-}" '/^frame [0-9]+:/{f=$2+0}/^drawing: /&&f>s+60{t+=$2;c++;if($2>w)w=$2}END{if(c)printf "%.0f, worst %d",t/c,w}' "$b/$n.log")
  echo "$n: mean ${now% *} ms, worst ${now#* }, drawing chip ${chip:--}, $(sed -n 's/.*memory left: //p' "$b/$n.log" | sort -n | head -1) left; before: $(cat "$b/$n.was" 2>/dev/null || echo -)"
  [ -z "$SAVE" ] || echo "$now" > "$b/$n.was"
done
