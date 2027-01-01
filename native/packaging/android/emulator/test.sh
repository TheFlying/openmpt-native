#!/bin/bash
# Runs in the container. Checks the package, and starts it with a MIDI file on an emulated Pixel Tablet.
set -euo pipefail
trap 'chown -R "$owner" /results' EXIT

app=com.github.theflying.openmptnative
tools=$ANDROID_HOME/build-tools/36.0.0
"$tools/apksigner" verify --min-sdk-version 28 /app.apk
"$tools/zipalign" -c -P 16 4 /app.apk
"$tools/aapt2" dump badging /app.apk | grep -E "^(package|minSdkVersion|targetSdkVersion|native-code)"
"$tools/aapt2" dump badging /app.apk | grep -q "^package: name='$app'"
case $ARCH in aarch64) abi=arm64-v8a ;; *) abi=$ARCH ;; esac
"$tools/aapt2" dump badging /app.apk | grep -q "^native-code: '$abi'$"
[ "$ARCH" = x86_64 ] || exit 0

export HOME=/avd ANDROID_AVD_HOME=/avd PATH=$PATH:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$ANDROID_HOME/cmdline-tools/latest/bin
mkdir -p /avd
echo no | avdmanager create avd -n tablet -k "system-images;android-36;google_apis;x86_64" -d pixel_tablet > /dev/null
emulator -avd tablet -no-window -no-audio -no-boot-anim -gpu swiftshader_indirect -memory 4096 -no-snapshot -no-metrics > /tmp/emulator.log 2>&1 &
trap 'kill %1 || true; chown -R "$owner" /results' EXIT
timeout 400 bash -c 'adb wait-for-device; until [ "$(adb shell getprop sys.boot_completed)" = 1 ]; do sleep 2; done' || { cat /tmp/emulator.log; exit 1; }

adb install /app.apk
adb shell appops set $app MANAGE_EXTERNAL_STORAGE allow
adb push /results/test.mid /storage/emulated/0/Download/test.mid
adb logcat -c
adb shell am start -W -n $app/org.qtproject.qt.android.bindings.QtActivity
sleep 15
pid=$(adb shell pidof $app)
adb shell input keycombination KEYCODE_CTRL_LEFT KEYCODE_O
sleep 5
adb shell input text Download/test.mid
adb shell input keyevent KEYCODE_ENTER
sleep 15
adb shell input keyevent KEYCODE_F5
sleep 5
adb exec-out screencap -p > /results/android.png
adb logcat -d > /results/android.log
# Still the same process, and sound was played
if [ "$(adb shell pidof $app || true)" != "$pid" ]; then
	echo "The program has ended:"
	adb logcat -d -b crash | head -70
	exit 1
fi
grep -q "AAudioStream_requestStart.* returned 0" /results/android.log
echo "The program starts, opens a MIDI file and plays it."
