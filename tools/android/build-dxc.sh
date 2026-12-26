#!/bin/bash
# libdxcompiler.so for Android: DXC v1.8.2407, its table generators built for the PC first.
set -e
. "$(dirname "$0")/env.sh"
need_ndk
cd "$ROOT"
[ -d dxc ] || git clone -q --depth 1 -b v1.8.2407 https://github.com/microsoft/DirectXShaderCompiler.git dxc
cd dxc
[ -e external/SPIRV-Tools/CMakeLists.txt ] || git submodule update -q --init --depth 1
COMMON=(-G Ninja -C cmake/caches/PredefinedParams.cmake -DCMAKE_BUILD_TYPE=Release
  -DSPIRV_BUILD_TESTS=OFF -DHLSL_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_TESTS=OFF
  -DSPIRV_WERROR=OFF -DHLSL_ENABLE_DEBUG_ITERATORS=OFF)
if [ ! -x ../dxc-host/bin/clang-tblgen ]; then
  cmake -S . -B ../dxc-host "${COMMON[@]}" -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DCMAKE_CXX_FLAGS=-w
  ninja -C ../dxc-host -j ${JOBS:-5} llvm-tblgen clang-tblgen
fi
cmake -S . -B ../dxc-android "${COMMON[@]}" "${NDK_CMAKE[@]}" "-DCMAKE_CXX_FLAGS=-w $ARM64_FLAGS" -DCMAKE_C_FLAGS=-w \
  -DLLVM_TABLEGEN="$ROOT/dxc-host/bin/llvm-tblgen" -DCLANG_TABLEGEN="$ROOT/dxc-host/bin/clang-tblgen" \
  -DLLVM_DEFAULT_TARGET_TRIPLE=dxil-ms-dx -DLLVM_USE_HOST_TOOLS=OFF -DCMAKE_CROSSCOMPILING=ON
ninja -C ../dxc-android -j ${JOBS:-5} dxcompiler
echo "== DXC-ANDROID-DONE $(date)"
