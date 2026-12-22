#!/bin/sh
# Builds cachetrace (main.cpp says what it is) from a copy of ares's sources, which it leaves as they are.
#   sh tools/cachetrace/build.sh <ares sources (git clone https://github.com/ares-emulator/ares; tried with 0aafd85)> <where to>
# Needs clang++ (C++20) and nothing of the window, sound or Vulkan. Two minutes with four processors..
set -e
here=$(cd "$(dirname "$0")" && pwd); from=$(cd "$1" && pwd); mkdir -p "$2"; to=$(cd "$2" && pwd)
rm -rf "$to/src" "$to/o"; mkdir -p "$to/src" "$to/o"
for d in ares libco nall thirdparty; do cp -r "$from/$d" "$to/src/"; done
cd "$to/src"
patch -s -p1 < "$here/ares.patch"
sed -e 's/@[A-Z_]*@/cachetrace/g' -e '/resource\/resource.cpp/d' ares/ares/ares.cpp.in > ares/ares/ares.cpp
sljit="-DSLJIT_HAVE_CONFIG_PRE=1 -DSLJIT_HAVE_CONFIG_POST=1"
flags="-O2 -std=c++20 -w -march=native -Iares -Inall -I. -Ithirdparty -Ithirdparty/sljit/sljit_src -DPROFILE_PERFORMANCE -DBUILD_RELEASE -DCORE_N64 $sljit -fno-strict-aliasing -fwrapv"
{
  for s in memory/memory system/system cartridge/cartridge cic/cic controller/controller dd/dd mi/mi vi/vi ai/ai pi/pi pif/pif ri/ri si/si rdram/rdram cpu/cpu rsp/rsp rdp/rdp aleck64/aleck64; do echo "ares/n64/$s.cpp"; done
  echo ares/ares/ares.cpp; echo ares/ares/memory/fixed-allocator.cpp; echo nall/nall/nall.cpp; echo ares/component/processor/sm5k/sm5k.cpp; echo thirdparty/sljitAllocator.cpp
} | xargs -P 4 -I{} sh -c "clang++ $flags -c {} -o ../o/\$(basename {} .cpp).o"
clang++ $flags "-DARES_SOURCE=\"$to/src\"" -c "$here/main.cpp" -o ../o/main.o
clang -O2 -w -c libco/libco.c -o ../o/libco.o
clang -O2 -w -Ithirdparty $sljit -c thirdparty/sljit/sljit_src/sljitLir.c -o ../o/sljit.o
clang++ ../o/*.o -o ../cachetrace -lpthread -ldl
c++ -O3 -march=native "$here/place.cpp" -o ../place
