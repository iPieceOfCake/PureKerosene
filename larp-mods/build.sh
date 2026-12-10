#!/bin/sh
# Build Kerosene.asi from a Kerosene source folder with the Zig compiler (python3 -m ziglang).
# usage: ./build.sh /path/to/Kerosene-<version>
set -e
cd "$1"; mkdir -p build
python3 -m ziglang dlltool -d sdk/vicehook/ViceHook.def -l build/libViceHook.a -m i386:x86-64
rm -f build/*.o  # objects of deleted sources would otherwise be linked in
# third-party sources for the in-game renderer (src/gfx.cpp), fetched once, not committed:
# Dear ImGui v1.91.5 (MIT) and MinHook (BSD-2)
[ -d third/imgui ] || git clone -q --depth 1 --branch v1.91.5 https://github.com/ocornut/imgui.git third/imgui
[ -d third/minhook ] || git clone -q --depth 1 https://github.com/TsudaKageyu/minhook.git third/minhook
INC="-Isdk/vicehook/inc -Isrc -Ithird/imgui -Ithird/imgui/backends -Ithird/minhook/include"
mkdir -p build/third
for f in third/imgui/imgui.cpp third/imgui/imgui_draw.cpp third/imgui/imgui_tables.cpp third/imgui/imgui_widgets.cpp third/imgui/backends/imgui_impl_dx12.cpp; do
  [ build/third/$(basename $f .cpp).o -nt $f ] || python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 $INC -c $f -o build/third/$(basename $f .cpp).o &
done
for f in third/minhook/src/hook.c third/minhook/src/buffer.c third/minhook/src/trampoline.c third/minhook/src/hde/hde64.c; do
  [ build/third/$(basename $f .c).o -nt $f ] || python3 -m ziglang cc -target x86_64-windows-gnu -O2 -Ithird/minhook/include -c $f -o build/third/$(basename $f .c).o &
done
wait
ls src/*.cpp | INC="$INC" xargs -P 8 -I{} sh -c 'python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -fms-extensions -D_CRT_SECURE_NO_WARNINGS $INC -c {} -o build/$(basename {} .cpp).o'
python3 -m ziglang c++ -target x86_64-windows-gnu -shared -O2 build/*.o build/third/*.o build/libViceHook.a -luser32 -lgdi32 -lgdiplus -ld3d12 -ldxgi -ld3dcompiler_47 -lole32 -lwindowscodecs -o build/PureKerosene.asi
ls -la build/PureKerosene.asi
