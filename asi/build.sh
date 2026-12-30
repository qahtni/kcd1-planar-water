#!/bin/bash
# build.sh [core|all|static]: dev host PWRDebug.asi + reloadable PWRCore.dll into out/ (default all); static = one-file build.
# The usual loop is "./build.sh core" then push out/PWRCore.dll to Bin\Win64 (the host reloads it within a second).
set -eu
cd "$(dirname "$0")"; mkdir -p out
n=$(( $(cat out/.build_counter 2>/dev/null || echo 0) + 1 )); echo $n > out/.build_counter
B="$(date -u +%Y-%m-%dT%H:%M:%SZ) #$n"
CF="-Os -s -Wall -Wextra -ffreestanding -fno-builtin -fno-stack-protector -fasynchronous-unwind-tables -fno-strict-aliasing
  -fno-tree-loop-distribute-patterns -fno-ident -mno-stack-arg-probe -shared -nostdlib -nostartfiles -Wl,--no-insert-timestamp"
what=${1:-all}
if [ $what = all ]; then x86_64-w64-mingw32-gcc $CF -Wl,-e,DllMain -o out/PWRDebug.asi pwr_host.c -lkernel32; fi
if [ $what = all ] || [ $what = core ]; then
  x86_64-w64-mingw32-gcc $CF -DPWR_BUILD="\"$B\"" -Wl,-e,DllMain -o out/PWRCore.dll.tmp pwr_core.c -lkernel32
  mv out/PWRCore.dll.tmp out/PWRCore.dll; fi
if [ $what = measure ]; then x86_64-w64-mingw32-gcc $CF -DPWR_STATIC -DPWR_MEASURE -DPWR_BUILD="\"$B measure\"" -Wl,-e,DllMain -o out/measure/PlanarWaterReflections.asi pwr_host.c pwr_core.c -lkernel32; fi
if [ $what = static ]; then x86_64-w64-mingw32-gcc $CF -DPWR_STATIC -DPWR_BUILD="\"$B\"" -Wl,-e,DllMain -o out/PlanarWaterReflections.asi pwr_host.c pwr_core.c -lkernel32; fi
echo "built $what: $B"; ls -l out/ | grep -v counter | tail -n +2
