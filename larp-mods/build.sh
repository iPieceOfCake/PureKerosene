#!/bin/sh
# Build Kerosene.asi from a Kerosene source folder with the Zig compiler (python3 -m ziglang).
# usage: ./build.sh /path/to/Kerosene-<version>
set -e
cd "$1"; mkdir -p build
python3 -m ziglang dlltool -d sdk/vicehook/ViceHook.def -l build/libViceHook.a -m i386:x86-64
rm -f build/*.o  # objects of deleted sources would otherwise be linked in
ls src/*.cpp | xargs -P 8 -I{} sh -c 'python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -fms-extensions -D_CRT_SECURE_NO_WARNINGS -Isdk/vicehook/inc -Isrc -c {} -o build/$(basename {} .cpp).o'
python3 -m ziglang c++ -target x86_64-windows-gnu -shared -O2 build/*.o build/libViceHook.a -luser32 -lgdi32 -lgdiplus -o build/Kerosene.asi
ls -la build/Kerosene.asi
