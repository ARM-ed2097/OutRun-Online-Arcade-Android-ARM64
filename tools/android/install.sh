#!/bin/bash
# install.sh [assets folder] : installs $OUTRUN_ROOT/apk/outrun.apk on the phone adb sees and copies the program's
# files. With the folder of your imported game files (docs/ANDROID.md) it copies those too: once is enough.
# No root needed. Saves and settings already on the phone are kept.
set -e
. "$(dirname "$0")/env.sh"
APP_ID=${APP_ID:-outrun.recomp}
ADB=${ADB:-adb}
FOLDER=files/game
"$ADB" install -r "$ROOT/apk/outrun.apk"
# put <folder on the PC> <folder of the app> <names...>: adb cannot write in the app's own folder, run-as can.
put() {
  local from=$1 to=$2; shift 2
  tar -C "$from" -cf "$ROOT/apk/transfer.tar" "$@"
  "$ADB" push "$ROOT/apk/transfer.tar" /data/local/tmp/outrun-transfer.tar
  rm -f "$ROOT/apk/transfer.tar"
  "$ADB" shell "run-as $APP_ID mkdir -p $to && cat /data/local/tmp/outrun-transfer.tar | run-as $APP_ID tar -xf - -C $to; r=\$?; rm -f /data/local/tmp/outrun-transfer.tar; exit \$r"
}
put "$ROOT/apk/files" $FOLDER hud native_pipelines.bin defaults.toml
"$ADB" shell "run-as $APP_ID ls $FOLDER/outrun.toml" > /dev/null 2>&1 || put "$ROOT/apk/files" $FOLDER outrun.toml
if [ -n "$1" ]; then
  [ -f "$1/default.xex" ] || { echo "No default.xex in $1: is it the imported assets folder?"; exit 1; }
  put "$1" $FOLDER/assets .
fi
echo "== INSTALL-DONE"
