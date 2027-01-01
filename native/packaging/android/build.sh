# Included by in-container.sh. ARCH is the processor of the device, the tools always run on x86_64.
case $ARCH in
	x86_64) qt=android_x86_64 ;;
	aarch64) qt=android_arm64_v8a ;;
esac
export GRADLE_USER_HOME=$work/gradle
"/opt/qt/current/$qt/bin/qt-cmake" -S source/native -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=/opt/qt/current/gcc_64 \
	-DANDROID_SDK_ROOT="$ANDROID_HOME" -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" -DANDROID_FILES=/opt/files -DANDROID_WINE=/opt/wine \
	-DANDROID_VERSION_CODE="$(git -C /src rev-list --count "$COMMIT")" -DANDROID_VERSION_NAME="$VERSION-$REVISION"
cmake --build build -j "$JOBS" --target apk

# Android only installs an update if it has the same signature as the version before
key=$work/key.jks
export KEY_PASSWORD=${ANDROID_KEY_PASSWORD:-temporary}
if [ -n "${ANDROID_KEY:-}" ]; then
	base64 -d <<< "$ANDROID_KEY" > "$key"
elif [ -n "${NEEDS_KEY:-}" ]; then
	echo "Releases need the permanent key in ANDROID_KEY." >&2
	exit 1
else
	echo "Note: signed with a key made for this package only. Updates need to uninstall it first."
	keytool -genkeypair -keystore "$key" -storepass:env KEY_PASSWORD -alias openmpt -keyalg RSA -keysize 3072 -validity 10000 -dname "CN=Temporary"
fi
tools=$ANDROID_HOME/build-tools/36.0.0
"$tools/zipalign" -P 16 4 build/android-build/openmpt-native.apk aligned.apk
"$tools/apksigner" sign --ks "$key" --ks-pass env:KEY_PASSWORD --out "/out/OpenMPT-$VERSION-$REVISION-android-$ARCH.apk" aligned.apk
"$tools/apksigner" verify --print-certs "/out/OpenMPT-$VERSION-$REVISION-android-$ARCH.apk" | grep "SHA-256 digest"
rm -f "/out/"*.idsig "$key"
