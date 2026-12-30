#!/bin/bash
# test.sh: offline check of the host + core hot reload under wine against the stock game DLL (no game, ~15 s).
set -u
cd "$(dirname "$0")"; export WINEDEBUG=-all
DLL=~/projects/kcd1-dlss/work/kcd/WHGame.dll; T=test/tmp; rm -rf $T; mkdir -p $T
./build.sh all > $T/build.log 2>&1 || { tail $T/build.log; exit 1; }
grep -c warning: $T/build.log | sed 's/^/warnings: /'
cp out/PWRDebug.asi out/PWRCore.dll $T/
CF="-Os -s -ffreestanding -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns -mno-stack-arg-probe -shared -nostdlib -nostartfiles"
x86_64-w64-mingw32-gcc $CF -DPWR_BUILD='"test2"' -DPWR_TEST_NO_PRE -Wl,-e,DllMain -o $T/PWRCore2.dll pwr_core.c -lkernel32 || exit 1
x86_64-w64-mingw32-gcc -O2 -o $T/hot_test.exe test/hot_test.c || exit 1
( cd $T && timeout 120 wine hot_test.exe . "$(winepath -w "$DLL")" ); rc=$?
echo "--- log"; cut -c1-230 $T/PWRDebug.log
exit $rc
