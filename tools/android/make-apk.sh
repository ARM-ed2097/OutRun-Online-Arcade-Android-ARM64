#!/bin/bash
# Packs $OUTRUN_ROOT/apk/lib into $OUTRUN_ROOT/apk/outrun.apk and signs it with a key of your own (made at the first
# run; keep it, Android refuses an update signed with another). The APK holds code generated from your copy of the
# game: it is for you alone, do not share it.
# Needs a JDK (17 or newer), and the Android SDK's platform 35 and build-tools 35 in ANDROID_HOME.
set -e
. "$(dirname "$0")/env.sh"
APP_ID=${APP_ID:-outrun.recomp}
KEY=${KEY:-$ROOT/outrun-apk-key.p12}
TOOLS=${ANDROID_HOME:-}/build-tools/${BUILD_TOOLS:-35.0.0}
ANDROID_JAR=${ANDROID_JAR:-${ANDROID_HOME:-}/platforms/android-35/android.jar}
AAPT2=${AAPT2:-$TOOLS/aapt2} D8=${D8:-$TOOLS/d8} ZIPALIGN=${ZIPALIGN:-$TOOLS/zipalign} APKSIGNER=${APKSIGNER:-$TOOLS/apksigner}
SDL=$ROOT/rexglue-sdk/thirdparty/sdl3/android-project/app/src/main/java
[ -f "$ANDROID_JAR" ] || { echo "No $ANDROID_JAR: set ANDROID_HOME"; exit 1; }
[ -f "$STAGE/libmain.so" ] || { echo "No libmain.so in $STAGE: run build-game.sh first"; exit 1; }
VERSION=$(tr -d ' \r\n' < "$GAME/VERSION")
W=$ROOT/apk/work
rm -rf "$W"
mkdir -p "$W/classes" "$W/dex"
javac --release 11 -nowarn -cp "$ANDROID_JAR" -d "$W/classes" $(find "$SDL" "$GAME/android/java" -name '*.java')
"$D8" --release --min-api $API --lib "$ANDROID_JAR" --output "$W/dex" $(find "$W/classes" -name '*.class')
"$AAPT2" compile --dir "$GAME/android/res" -o "$W/res.zip"
"$AAPT2" link -o "$W/base.apk" -I "${RESOURCES:-$ANDROID_JAR}" --manifest "$GAME/android/AndroidManifest.xml" \
  --rename-manifest-package "$APP_ID" --version-code ${VERSION_CODE:-1} --version-name "$VERSION" "$W/res.zip"
python3 - "$W" "$ROOT/apk" <<'P'
import glob, os, sys, zipfile
work, apk = sys.argv[1:]
with zipfile.ZipFile(work + '/base.apk', 'a', zipfile.ZIP_DEFLATED) as z:
    z.write(work + '/dex/classes.dex', 'classes.dex')
    for f in sorted(glob.glob(apk + '/lib/arm64-v8a/*.so')):
        z.write(f, 'lib/arm64-v8a/' + os.path.basename(f))
P
"$ZIPALIGN" -f 4 "$W/base.apk" "$W/aligned.apk"
[ -f "$KEY" ] || keytool -genkeypair -keystore "$KEY" -storetype PKCS12 -storepass outrun -alias outrun -keyalg RSA \
  -keysize 2048 -validity 10000 -dname "CN=OutRun private build"
"$APKSIGNER" sign --ks "$KEY" --ks-pass pass:outrun --out "$ROOT/apk/outrun.apk" "$W/aligned.apk"
echo "== APK-DONE $ROOT/apk/outrun.apk"
