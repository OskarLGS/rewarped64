#!/bin/sh
# One command for the checks a change needs, and no more: it looks at which files are not as they were when a check last passed.
#   sh tools/verify.sh            what is needed
#   sh tools/verify.sh pc|n64|all one part, or all again
# One line per check; everything else goes to build/verify/*.log, to be read only when a line says BAD.
# A check that passed is remembered by the contents of the files it depends on (build/verified, shared by all the worktrees) and
# not run again until they change: documents alone need nothing, n64/ alone does not need the PC's.
# N64: wants N64_INST and, for the times, CT = the cachetrace program (tools/cachetrace/build.sh).
cd "$(dirname "$0")/.." || exit 1
data=$(cd "$(git rev-parse --git-common-dir)/.." && pwd)/build; done=$data/verified; log=build/verify; mkdir -p "$done" $log
[ -e extracted ] || ln -s "$data/../extracted" extracted
case "$1" in ""|pc|n64|all) ;; *) echo "verify.sh [pc|n64|all]"; exit 2;; esac
[ -z "$N64_INST" ] && [ -f build/tools.env ] && . build/tools.env && PATH=$N64_INST/bin:$PATH # as bench.sh does
[ -n "$N64_INST" ] || [ "$1" = pc ] || echo "note: no N64_INST, the console's part is NOT checked"
mkdir $log/running 2>/dev/null || { echo "already running here (or cut short: rmdir $log/running)"; exit 2; }; trap 'rmdir $log/running' EXIT; trap 'exit 3' INT TERM
LC_ALL=C; export LC_ALL # the same order of files everywhere
want=${1:-needed}; bad=0; jobs=$(nproc 2>/dev/null || echo 4)
sum() { cat "$@" 2>/dev/null | cksum | cut -d' ' -f1; }
pc=pc-$(sum Makefile runtime/*.[ch] runtime/natives.txt tools/recomp*.py tools/analyze.py tools/sweep.py tools/autoplay.py)
rom=n64-$(sum n64/Makefile n64/*.[chS] n64/*.inc n64/*.ld n64/level_use.txt runtime/*.[ch] runtime/natives.txt tools/recomp*.py tools/levelcode.py)
line() { [ "$1" = ok ] || bad=1; printf '%-4s %s\n' "$1" "$2"; }
skip() { [ "$want" = needed ] && [ -f "$done/$1" ] && echo "ok   $2: nothing has changed since $(cat "$done/$1")"; }
states() { # <name> <program> <executable> <disc> <recording>: both engines end the same
  a=$("$2" "$3" "$4" 999999 "$5" 2>&1 | sed -n 's/^state.*: //p'); b=$(R64_INTERPRET=1 "$2" "$3" "$4" 999999 "$5" 2>&1 | sed -n 's/^state.*: //p')
  [ -n "$a" ] && [ "$a" = "$b" ] && echo "ok $1 $a" || echo "BAD $1 $a $b"; }

if [ "$want" != n64 ] && ! skip "$pc" PC; then
  was=$bad; bad=0; : > $log/states
  for r in usa usa1 usa2; do for few in "" 1; do
    make -j"$jobs" REGION=$r FEW=$few > $log/make-$r$few.log 2>&1 || line BAD "PC build $r FEW=$few"; done; done
  python3 -I tools/callargs.py extracted/usa/SCUS_942.44 > $log/callargs.log && line ok "arguments of the calls to the game" || line BAD "arguments of the calls to the game"
  python3 -I tools/comesback.py > $log/comesback.log && line ok "places where calls come back" || line BAD "places where calls come back"
  make test > $log/test.log 2>&1 && line ok "make test" || line BAD "make test"
  U=extracted/usa/SCUS_942.44; O=extracted/usa1/SCUS_949.00; T=extracted/usa2/SCUS_941.54
  for f in "" -few; do
    states "usa$f" build/pc$f/trace $U "$data/usa/nodemo.pack" "$data/level1s.rec" >> $log/states &
    states "usa1$f" build/pc-usa1$f/trace $O "$data/usa1/disc.pack" "$data/first1.rec" >> $log/states &
    states "usa2$f" build/pc-usa2$f/trace $T "$data/usa2/disc.pack" "$data/second1.rec" >> $log/states &
  done
  # as the N64 runs: the start, and level 1 from its snapshot. (Ours take no time while comparing, and a recording can go another way: on
  # 25-12-2026 it stopped entering the level and a third as much was compared. So how much is asked too, and level code)
  R64_NATIVE=check R64_CD=direct R64_HW=direct build/pc/trace $U "$data/usa/nodemo.pack" 999999 "$data/level1s.rec" > $log/natives-usa.log 2>&1 &
  R64_NATIVE=check R64_CD=direct R64_HW=direct R64_SNAPSHOT_IN="$data/usa/frame14820-n64.snap" build/pc/trace $U "$data/usa/nodemo.pack" 999999 "$data/level1s.rec" > $log/natives-level1.log 2>&1 &
  R64_NATIVE=check build/pc-usa1/trace $O "$data/usa1/disc.pack" 999999 "$data/first1.rec" > $log/natives-usa1.log 2>&1 &
  R64_NATIVE=check build/pc-usa2/trace $T "$data/usa2/disc.pack" 999999 "$data/second1.rec" > $log/natives-usa2.log 2>&1 &
  wait
  n=$(grep -c '^ok' $log/states); [ "$n" = 6 ] && line ok "both engines the same, three games, FEW and not" || { line BAD "engines: $n of 6 the same"; grep BAD $log/states; }
  n=$(cat $log/natives-*.log | grep -a different | grep -a -v -c ' 0 different'); k=$(cat $log/natives-*.log | grep -a -c ' 0 different')
  l=$(grep -a -c '^native 00.* 0 different' $log/natives-level1.log)
  [ "$n" = 0 ] && [ "$k" -gt 1000 ] && [ "$l" -gt 50 ] && line ok "routines by hand: $k, $l of them of level files, 0 different" || line BAD "routines by hand: $n different, $k equal, $l of level files"
  python3 -I tools/sweep.py build/pc/trace $U "$data/usa/nodemo.pack" 80014BC8 fast=1 > $log/sweep.log 2>&1
  tail -1 $log/sweep.log | grep -q '^42 levels, 0 with' && line ok "42 level files, both engines the same" || { line BAD "level files"; grep DIFFERENT $log/sweep.log | cut -c1-80 | head -5; }
  [ $bad = 0 ] && date '+%d-%m-%Y %H:%M' > "$done/$pc"; [ $was = 0 ] || bad=1
fi

if [ "$want" != pc ] && [ -n "$N64_INST" ] && ! skip "$rom" N64; then
  was=$bad; bad=0; mkdir -p build/test; : > build/test/libdragon.h
  for v in "" "-DR64_FOUR" "-DR64_EUR -DLIGHT_LAYER"; do # with the compiler's checks of memory: no other test looks at draw.c (LD_PRELOAD: they have to be the first library)
    l=draw$(echo "$v" | tr -dc A-Z)
    gcc -O1 -fsanitize=address,undefined -fno-sanitize=shift -ftrivial-auto-var-init=pattern $v -o build/test/$l.exe -Ibuild/test -Iruntime n64/test_draw.c runtime/gte.c -lm > $log/$l.log 2>&1 && env -u LD_PRELOAD build/test/$l.exe >> $log/$l.log 2>&1 &&
      line ok "drawing commands (test_draw $v)" || line BAD "drawing commands (test_draw $v)"
  done
  time_of() { # <name> <region> <pack> <snapshot> <recording> <from> <to> <most ms>
    d=../build/n64$2; [ $2 = usa ] && d=../build/n64
    rm -f $log/time-$1.log # or a ROM that does not build would be given the times of the last that did
    rm -f n64/rewarped64.z64 # the three games write the same file, and make would keep the one of the game before
    make -C n64 -j"$jobs" REGION=$2 BUILD_DIR=$d IMAGE="$data/$3" SNAPSHOT="$data/$4" REC="$data/$5" EXTRA= > $log/rom-$1.log 2>&1 || { line BAD "ROM $1 does not build"; return; }
    [ -n "$CT" ] || { line ok "ROM $1 builds"; return; }
    cp n64/rewarped64.z64 $log/$1.z64; ( timeout 900 "$CT" $log/$1.z64 - $6 $7 > $log/time-$1.log 2>&1; rm $log/$1.z64 ) & }
  tell() { [ -n "$CT" ] || return; m=$(awk -v b=$2 '/ms for 60/&&$2+0>b{s+=$3;c++}END{if(c)printf "%.0f",s/c}' $log/time-$1.log); l=$(sed -n 's/.*memory left: //p' $log/time-$1.log | sort -n | head -1)
    [ -n "$m" ] && [ "$m" -le $3 ] && line ok "$1: $m ms, $l left" || line BAD "$1: ${m:-nothing} ms (at most $3), $l left"; }
  time_of level1 usa usa/quick.pack usa/frame14820-n64.snap level1s.rec 14880 15300
  time_of beach usa1 usa1/disc.pack usa1/frame3000.snap first1.rec 3060 3660
  time_of river usa2 usa2/disc.pack usa2/frame8400.snap second1.rec 8460 8880
  wait; tell level1 14880 1040; tell beach 3060 1230; tell river 8460 1830
  # from power-on, as a player does: the times above are from snapshots, and on 27-12-2026 a ROM with good ones did not start
  if [ -n "$CT" ]; then
    for r in usa eur jpn; do
      p=; for f in "$data/$r/quick.pack" "$data/$r"/*both.pack "$data/$r/cart.pack" "$data/$r"/*-cart.pack; do [ -z "$p" ] && [ -f "$f" ] && p=$f; done
      [ -n "$p" ] || { line ok "$r: no pack, its start is NOT checked"; continue; }
      d=../build/n64$r; [ $r = usa ] && d=../build/n64
      rm -f n64/rewarped64.z64 $log/start-$r.log
      make -C n64 -j"$jobs" REGION=$r BUILD_DIR=$d IMAGE="$p" SNAPSHOT= REC= EXTRA= > $log/rom-start-$r.log 2>&1 || { line BAD "ROM $r does not build"; continue; }
      cp n64/rewarped64.z64 $log/start-$r.z64; ( [ $r = eur ] && export PAL=1; timeout 900 "$CT" $log/start-$r.z64 - 0 900 > $log/start-$r.log 2>&1; rm $log/start-$r.z64 ) &
    done
    p=$data/usa/both.pack; rm -f $log/start-four.log $log/start-eight.log # the ROM for both consoles: the program for 4 MB has 30 KB to spare, and any function that grows may take them
    if [ ! -f "$p" ]; then line ok "four: no both.pack, the ROM for both consoles is NOT checked"
    elif rm -f n64/rewarped64.z64; make -C n64 -j"$jobs" both IMAGE="$p" SNAPSHOT= REC= EXTRA= > $log/rom-start-four.log 2>&1; then
      cp n64/rewarped64.z64 $log/start-four.z64; ( NOPAK=1 timeout 900 "$CT" $log/start-four.z64 - 0 900 > $log/start-four.log 2>&1; rm $log/start-four.z64 ) &
      cp n64/rewarped64.z64 $log/start-eight.z64; ( timeout 900 "$CT" $log/start-eight.z64 - 0 900 > $log/start-eight.log 2>&1; rm $log/start-eight.z64 ) &
    else line BAD "ROM four does not build"; fi
    for r in eur jpn; do # the same without the Expansion Pak for the other two discs: only its program, the rest is as above
      p=$data/$r/both.pack; [ $r = eur ] && p=$(ls "$data"/eur/*-both.pack 2>/dev/null | head -1)
      rm -f $log/start-four-$r.log; [ -f "$p" ] || { line ok "four-$r: no pack, its start is NOT checked"; continue; }
      rm -f n64/rewarped64.z64
      make -C n64 -j"$jobs" FOUR=1 REGION=$r BUILD_DIR=../build/n64${r}four IMAGE="$p" SNAPSHOT= REC= EXTRA= > $log/rom-start-four-$r.log 2>&1 || { line BAD "ROM four-$r does not build"; continue; }
      cp n64/rewarped64.z64 $log/start-four-$r.z64; ( export NOPAK=1; [ $r = eur ] && export PAL=1; timeout 900 "$CT" $log/start-four-$r.z64 - 0 900 > $log/start-four-$r.log 2>&1; rm $log/start-four-$r.z64 ) &
    done
    wait
    for r in usa eur jpn four eight four-eur four-jpn; do [ -f $log/start-$r.log ] || continue
      if grep -aq 'FATAL\|unmapped' $log/start-$r.log || ! grep -aq '^frame 840:' $log/start-$r.log; then line BAD "$r: its start"; else line ok "$r: starts, 900 frames"; fi; done
  fi
  [ $bad = 0 ] && date '+%d-%m-%Y %H:%M' > "$done/$rom"; [ $was = 0 ] || bad=1
fi
exit $bad
