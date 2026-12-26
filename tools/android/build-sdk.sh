#!/bin/bash
# The ReXGlue runtime for Android, installed to $OUTRUN_ROOT/sdk-android (docs/ANDROID.md).
set -e
. "$(dirname "$0")/env.sh"
need_ndk
cd "$ROOT/rexglue-sdk"
MAP="-ffile-prefix-map=$ROOT/rexglue-sdk=rexglue-sdk"
B=out/build/android-arm64
cmake -S . -B $B "${NDK_CMAKE[@]}" "-DCMAKE_C_FLAGS=$ARM64_FLAGS $MAP" "-DCMAKE_CXX_FLAGS=$ARM64_FLAGS $MAP" \
  -DCMAKE_INSTALL_PREFIX="$ROOT/sdk-android" -DCMAKE_EXPORT_NO_PACKAGE_REGISTRY=ON \
  -DREXGLUE_USE_VULKAN=ON -DREXGLUE_OUTRUN_SPATIAL_FILTERS=ON -DREXGLUE_BUILD_TESTS=OFF
cmake --build $B --parallel ${JOBS:-5}
cmake --install $B
echo "== SDK-ANDROID-DONE $(date)"
