#!/bin/sh
# Builds PureKerosene's ViceHook.dll: ViceHook's larp-support branch at a204bbb (0.3.2 plus the pad fix Kerosene 0.10.1
# ships: SDL pads read from the layer's own reads, no freeze when a Bluetooth DualSense drops), plus purekerosene.patch:
#   - no Insert hotkey (a stray press reloaded every plugin and dropped the DX12 menu); the console (`) and its
#     reload command stay
#   - an export, reloadPlugins(), for PureKerosene's Render & Experimental > Reload Plugins
# usage: sh larp-mods/vicehook/build.sh  ->  larp-mods/vicehook/build/ViceHook.dll
set -e
here="$(cd "$(dirname "$0")" && pwd)"
w="$here/build"; mkdir -p "$w"; cd "$w"
[ -d vicehook ] || git clone -q https://github.com/ACDevkit/vicehook.git vicehook
cd vicehook && git fetch -q origin larp-support && git checkout -q -f a204bbb && git apply "$here/purekerosene.patch" && cd ..
[ -d minhook ] || git clone -q --depth 1 --branch v1.3.3 https://github.com/TsudaKageyu/minhook.git minhook
mkdir -p obj && rm -f obj/*.o
CXX="python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -fms-extensions -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -include share.h -Ivicehook/sdk/inc -Ivicehook/src -Iminhook/include"
for f in core overlay console trace input spawn; do $CXX -c vicehook/src/$f.cpp -o obj/$f.o; done
for f in buffer hook trampoline; do python3 -m ziglang cc -target x86_64-windows-gnu -O2 -Iminhook/include -c minhook/src/$f.c -o obj/mh_$f.o; done
python3 -m ziglang cc -target x86_64-windows-gnu -O2 -c minhook/src/hde/hde64.c -o obj/mh_hde64.o
python3 -m ziglang c++ -target x86_64-windows-gnu -shared -O2 obj/*.o -lpsapi -ld2d1 -ldwrite -lwindowscodecs -lole32 -luser32 -lgdi32 -lshell32 -ladvapi32 -lwinmm -o ViceHook.dll
cd vicehook && git checkout -q -- . && cd ..
ls -la ViceHook.dll
