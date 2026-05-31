#!/bin/bash
# 一键编译脚本：先编译 libdxfrw，再编译 cad_extract
set -e
cd "$(dirname "$0")"

export PATH="/c/msys64/mingw64/bin:$PATH"

echo "=== 应用补丁 ==="
cd libdxfrw
git apply ../patches/iconv_fix.patch 2>/dev/null || echo "补丁已应用或不适用"

echo "=== 编译 libdxfrw ==="
bash build_mingw.sh
cd ..

echo ""
echo "=== 编译 cad_extract ==="
rm -rf build
cmake -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -B build 2>&1
cmake --build build 2>&1

echo ""
echo "=== 完成 ==="
ls -lh build/cad_extract.exe
