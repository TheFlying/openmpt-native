# Google's SDK and NDK are used under https://developer.android.com/studio/terms; building this image accepts these terms.
FROM debian:trixie-slim
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
	ca-certificates cmake curl git libglib2.0-0t64 make ninja-build openjdk-21-jdk-headless pkg-config python3 python3-venv unzip \
	&& rm -rf /var/lib/apt/lists/*

ENV ANDROID_HOME=/opt/android ANDROID_NDK_ROOT=/opt/android/ndk/27.2.12479018
RUN curl -fsSLo /tmp/tools.zip https://dl.google.com/android/repository/commandlinetools-linux-17093898_latest.zip \
	&& echo "004febf4fc1c08a429c3a8bb9811ce5b48c69652  /tmp/tools.zip" | sha1sum -c \
	&& unzip -q /tmp/tools.zip -d /tmp && mkdir -p $ANDROID_HOME/cmdline-tools && mv /tmp/cmdline-tools $ANDROID_HOME/cmdline-tools/latest && rm /tmp/tools.zip \
	&& (yes || true) | $ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager --licenses > /dev/null \
	&& $ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager "platform-tools" "platforms;android-36" "build-tools;36.0.0" "ndk;27.2.12479018" > /dev/null \
	&& chmod -R a+rX $ANDROID_HOME

# Qt for the two kinds of devices, and for this system (its tools are needed for the build)
ARG QT=6.11.0
RUN python3 -m venv /opt/aqt && /opt/aqt/bin/pip install -q aqtinstall==3.3.0 \
	&& /opt/aqt/bin/aqt install-qt linux desktop $QT linux_gcc_64 -O /opt/qt --archives qtbase icu \
	&& for abi in arm64_v8a x86_64; do /opt/aqt/bin/aqt install-qt all_os android $QT android_$abi -O /opt/qt --archives qtbase || exit 1; done \
	&& ln -s $QT /opt/qt/current && chmod -R a+rX /opt/qt

# Fonts that look like those of Windows, and a small sound bank for MIDI files
RUN apt-get update && apt-get install -y --no-install-recommends fluidr3mono-gm-soundfont fonts-liberation \
	&& rm -rf /var/lib/apt/lists/* && mkdir -p /opt/files/fonts /opt/files/soundfonts \
	&& cp /usr/share/fonts/truetype/liberation/LiberationSans-*.ttf /usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf /opt/files/fonts/ \
	&& cp -L /usr/share/sounds/sf3/FluidR3Mono_GM.sf3 /opt/files/soundfonts/
