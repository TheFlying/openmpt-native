# Google's emulator with the build tools, for test.sh
FROM openmpt-package-android
RUN apt-get update && apt-get install -y --no-install-recommends libasound2t64 libdbus-1-3 libegl1 libgbm1 libgl1 libnss3 libpulse0 libsm6 libx11-xcb1 \
	libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 libxcb-xkb1 libxcomposite1 \
	libxcursor1 libxdamage1 libxi6 libxkbcommon-x11-0 libxkbfile1 libxtst6 && rm -rf /var/lib/apt/lists/*
RUN $ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager "emulator" "system-images;android-36;google_apis;x86_64" > /dev/null
COPY test.sh /test.sh
