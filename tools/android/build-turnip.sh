#!/bin/bash
# Turnip, Mesa's Vulkan driver for Qualcomm Adreno chips, as the APK carries it. Not for phones with another
# graphics chip (docs/ANDROID.md). Needs meson, ninja, python3-mako and python3-yaml.
set -e
. "$(dirname "$0")/env.sh"
need_ndk
V=26.3.3
mkdir -p "$ROOT/turnip"
cd "$ROOT/turnip"
if [ ! -d mesa-$V ]; then
  curl -fsSL -o mesa-$V.tar.xz https://archive.mesa3d.org/mesa-$V.tar.xz
  tar xf mesa-$V.tar.xz
  patch -d mesa-$V -p1 < "$HERE/../../patches/turnip-kgsl-priority.patch"
fi
FLAGS="'${ARM64_FLAGS// /\',\'}'"
cat > android.ini <<I
[binaries]
c = ['$LLVM/bin/aarch64-linux-android$API-clang']
cpp = ['$LLVM/bin/aarch64-linux-android$API-clang++','-fno-exceptions','-fno-unwind-tables','-fno-asynchronous-unwind-tables']
ar = '$LLVM/bin/llvm-ar'
strip = '$LLVM/bin/llvm-strip'
pkg-config = '/bin/false'
c_ld = 'lld'
cpp_ld = 'lld'
[properties]
needs_exe_wrapper = true
[built-in options]
cpp_link_args = ['-static-libstdc++']
c_args = [$FLAGS]
cpp_args = [$FLAGS]
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'armv8'
endian = 'little'
I
cd mesa-$V
[ -d build-android ] || ${MESON:-meson} setup build-android --cross-file ../android.ini --buildtype release -Db_ndebug=true \
  -Dplatforms=android -Dplatform-sdk-version=35 -Dandroid-stub=true -Dandroid-libbacktrace=disabled \
  -Dvulkan-drivers=freedreno -Dfreedreno-kmds=kgsl -Dgallium-drivers= -Dglx=disabled -Degl=disabled -Dgbm=disabled \
  -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Dllvm=disabled -Dvulkan-layers= -Dtools= -Dvulkan-beta=false \
  -Dlibunwind=disabled -Dvalgrind=disabled -Dvideo-codecs= -Dzstd=disabled
ninja -C build-android -j ${JOBS:-5}
mkdir -p "$STAGE"
"$LLVM/bin/llvm-strip" --strip-unneeded -o "$STAGE/libvulkan_freedreno.so" build-android/src/freedreno/vulkan/libvulkan_freedreno.so
# (libhardware.so: what Turnip asks for, and an app may not open)
"$LLVM/bin/aarch64-linux-android$API-clang" -shared -O2 -Wl,-soname,libhardware.so -o "$STAGE/libhardware.so" "$HERE/../../android/hardware_stub.c"
echo "== TURNIP-DONE $(date)"
