#!/bin/sh
# Times moments of the USA disc's levels on the console, all at once, after one build:
#   sh tools/bench.sh 10 10:9000 03 play      level files (hexadecimal) from a frame (6000 if none); play: level1s.rec, from 14,820
#   PROF=1 sh tools/bench.sh 10               and where the worst second of each went (PROF_AT=240: the one so many frames on): build/bench/<moment>.prof (tools/cachetrace/misses.py)
#   TASKS=1 sh tools/bench.sh 10              the same by task, and what the RSP and the drawing chip did meanwhile: build/bench/<moment>.tasks (tools/cachetrace/tasks.py)
#   JOBS=1                                    one at a time, when the machine has other things to do
# A moment made by tools/heavy.py snap (10v25:6220) is named in the same way: its snapshot is in build/bench, with its recording.
#   REGION=eur PACK=<that disc's pack> ...    the European disc (60 of its frames are 1,200 ms, not 1,000); jpn: the Japanese one
#   POOL=896 PACK=<a pack made with cut>       the build for 4 MB, the game's memory by pieces (docs/14)
#   FOUR=1 PACK=...                             the whole of that build; "left" is then of 8 MB: over 4,096 KB it fits (a snapshot needs more than 4 MB to be read)
# One line per moment: mean, worst second, the same of the work alone (`game`, in the seconds when no page of a level arrives), what the drawing chip
# would take on a console (docs/06, "And the chip that paints"), memory left, change since the last run with SAVE=1. BAD: the program stopped; its log says where.
# PACK=<file>: with that pack instead of build/usa/quick.pack. Snapshots are made once and kept in build/bench. Wants N64_INST and CT, the cachetrace program (tools/cachetrace/build.sh).
cd "$(dirname "$0")/.." || exit 1
[ -f build/tools.env ] && . build/tools.env # this machine's N64_INST and CT, if written there
[ -n "$N64_INST" ] && [ -x "$CT" ] || { echo "bench.sh: N64_INST and CT, here or in build/tools.env"; exit 1; }
region=${REGION:-usa}; own=; trace=build/pc/trace; n64=build/n64
case $region in
usa) exe=SCUS_942.44 level=80014BC8;;
eur) exe=SCES_014.20 level=80014C70;;
jpn) exe=SCPS_100.73 level=80014D20;;
*) echo "bench.sh: no such REGION"; exit 2;; esac
[ $region = usa ] || { [ -n "$PACK" ] || { echo "bench.sh: PACK, that disc's"; exit 2; }; own=/$region; trace=build/pc-$region/trace; n64=build/n64$region; }
rec=$PWD/build/bench/auto.rec; b=$PWD/build/bench$own; mkdir -p "$b"; PATH=$N64_INST/bin:$PATH; pack=${PACK:-$PWD/build/usa/quick.pack}; jobs=${JOBS:-$(nproc)}; [ -z "$TASKS" ] || export PROF=1 TASKS
[ -z "$POOL" ] || n64=${n64}pool # make's POOL and FOUR: from the environment
[ -z "$FOUR" ] || n64=${n64}four
[ -f "$rec" ] || python3 -I tools/autoplay.py "$rec" 12000 1
[ -z "$own" ] || cp "$rec" "$b/auto.rec"
[ -x $trace ] || make -j"$jobs" REGION=$region > "$b/make.log" 2>&1 || exit 1
names=
for m in "$@"; do
  l=${m%:*}; f=${m#*:}; [ "$f" = "$m" ] && f=6000; [ "$l" = play ] && f=14820
  names="$names $l-$f"
  if [ "$l" = play ]; then cp build/usa/frame14820-n64.snap "$b/play-$f.snap"
  elif [ ! -f "$b/$l-$f.snap" ]; then R64_POKE=$level,5,$l,1 R64_NATIVE=objects R64_NODRAW=1 R64_CD=direct R64_HW=direct R64_SNAPSHOT_OUT="$b/$l-$f.snap" \
    R64_SNAPSHOT_FRAME=$f $trace extracted/$region/$exe "$pack" 999999 "$b/auto.rec" > /dev/null & fi
done
wait
for n in $names; do
  rec=$b/auto.rec; case $n in play*) rec=$PWD/build/level1s.rec;; esac
  [ ! -f "$b/$n.rec" ] || rec=$b/$n.rec
  make -C n64 -j"$jobs" REGION=$region BUILD_DIR=../$n64 SNAPSHOT="$b/$n.snap" REC="$rec" IMAGE="$pack" EXTRA="$EXTRA" > "$b/make.log" 2>&1 || { grep -E 'error|Error' "$b/make.log" | head; exit 1; }
  mv n64/rewarped64.z64 "$b/$n.z64"
done
[ -z "$PROF" ] || { mips64-elf-nm -n $n64/rewarped64.elf > "$b/syms"; }
for n in $names; do echo "$n"; done | xargs -P "$jobs" -I{} sh -c '
  n={}; f=${n#*-}; b='"$b"'; timeout 1500 "$CT" $b/$n.z64 - $((f + 60)) $((f + 480)) > $b/$n.log 2>&1
  [ -z "$PROF" ] || { at=$((f + ${PROF_AT:-0})); [ -n "$PROF_AT" ] || at=$(awk -v s=$f "/ms for 60/{f=\$2+0}/  ms: game/&&f>s+60&&\$3>w{w=\$3;a=f}END{print a-60}" $b/$n.log)
    timeout 1500 "$CT" $b/$n.z64 $b/$n.report $at $((at + 60)) > /dev/null 2>&1; python3 -I tools/cachetrace/misses.py $b/$n.report $b/syms 60 > $b/$n.prof; echo "the 60 frames from $at" >> $b/$n.prof
    [ -z "$TASKS" ] || { python3 -I tools/cachetrace/tasks.py $b/$n.report $b/syms '$n64'/rewarped64.map '$n64'; awk -v f=$((at + 60)) "/^frame /{on=\$2+0==f} /^p[ai]/{next} on" $b/$n.log; } > $b/$n.tasks; rm -f $b/$n.report; }
  rm -f $b/$n.z64'
for n in $names; do
  if grep -aq '^FATAL' "$b/$n.log"; then echo "BAD  $n: $(grep -a '^FATAL' "$b/$n.log" | head -1)"; continue; fi
  if grep -aq 'CPU EXCEPTION' "$b/$n.log"; then echo "BAD  $n: $(grep -a 'exception at' "$b/$n.log" | head -1), $(grep -a -A2 Backtrace "$b/$n.log" | sed -n 2,3p | tr -s ' \n' ' ')"; continue; fi
  now=$(awk -v s="${n#*-}" '/ms for 60/&&$2+0>s+60{t+=$3;c++;if($3>w)w=$3}END{if(c)printf "%.0f %d",t/c,w}' "$b/$n.log")
  chip=$(awk -v s="${n#*-}" '/^frame [0-9]+:/{f=$2+0}/^drawing: /&&f>s+60{t+=$2;c++;if($2>w)w=$2}END{if(c)printf "%.0f, worst %d",t/c,w}' "$b/$n.log")
  work=$(awk -v s="${n#*-}" '/ms for 60/{f=$2+0}/  ms: game/{g=$3}/pages unpacked/&&f>s+60{if($3)l++;else{t+=g;c++;if(g>w)w=g}}END{printf "work %.0f, worst %d%s",c?t/c:0,w,l?" (" l " s loading)":""}' "$b/$n.log")
  echo "$n: mean ${now% *} ms, worst ${now#* }, $work, drawing chip ${chip:--}, $(sed -n 's/.*memory left: //p' "$b/$n.log" | sort -n | head -1) left; before: $(cat "$b/$n.was" 2>/dev/null || echo -)"
  [ -z "$SAVE" ] || echo "$now" > "$b/$n.was"
done
