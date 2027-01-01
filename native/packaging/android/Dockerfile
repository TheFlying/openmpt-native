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

# For Windows plugins: Wine for Android (built by the GameNative project, LGPL), and FEX (MIT), which translates x86_64
# programs on ARM. FreeType is left out on purpose: with it, this Wine starts explorer.exe over and over.
ARG WINE_RELEASE=proton-11.0-3-20261229 FEX=FEX-2612.1 LLVM_MINGW=20261215
COPY wine.sh /opt/
RUN apt-get update && apt-get install -y --no-install-recommends g++-mingw-w64-x86-64-posix xz-utils && rm -rf /var/lib/apt/lists/* \
	&& mkdir /tmp/wine && cd /tmp/wine \
	&& for file in proton-wine-11.0-3-x86_64.wcp.xz proton-wine-11.0-3-arm64ec.wcp.xz; do \
		curl -fsSLO https://github.com/GameNative/proton-wine/releases/download/$WINE_RELEASE/$file || exit 1; done \
	&& echo "aef2dde1d2af22801bcff09d0df66505543d89d2a13e564e11a203d1b09ab542  proton-wine-11.0-3-x86_64.wcp.xz" | sha256sum -c \
	&& echo "c66610a38bbf9445756fa5352f99b4ba60c785bac923ec0bfc227e997d672b77  proton-wine-11.0-3-arm64ec.wcp.xz" | sha256sum -c \
	&& bash /opt/wine.sh proton-wine-11.0-3-x86_64.wcp.xz x86_64 /opt/wine/x86_64 \
	&& bash /opt/wine.sh proton-wine-11.0-3-arm64ec.wcp.xz arm64-v8a /opt/wine/arm64-v8a \
	&& rm -rf /tmp/wine && chmod -R a+rX /opt/wine
RUN mkdir -p /tmp/fex/llvm && cd /tmp/fex \
	&& curl -fsSLo llvm.tar.xz https://github.com/mstorsjo/llvm-mingw/releases/download/$LLVM_MINGW/llvm-mingw-$LLVM_MINGW-ucrt-ubuntu-22.04-x86_64.tar.xz \
	&& echo "7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be  llvm.tar.xz" | sha256sum -c \
	&& tar -xf llvm.tar.xz -C llvm --strip-components 1 && export PATH=/tmp/fex/llvm/bin:$PATH \
	&& git clone -q --depth 1 -b $FEX https://github.com/FEX-Emu/FEX.git source && cd source \
	&& git submodule update -q --init --depth 1 --recursive $(git config -f .gitmodules --get-regexp path | cut -d" " -f2 | grep -v "tests-bins\|posixtest\|Catch2") \
	&& cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=Data/CMake/toolchain_mingw.cmake -DMINGW_TRIPLE=arm64ec-w64-mingw32 \
		-DENABLE_LTO=False -DENABLE_ASSERTIONS=False -DENABLE_JEMALLOC_GLIBC_ALLOC=False -DBUILD_TESTING=False -DTUNE_ARCH=generic -DTUNE_CPU=none -DRANGES_NATIVE=OFF \
	&& ninja -C build arm64ecfex && install -m 644 build/Bin/libarm64ecfex.dll /opt/wine/arm64-v8a/wine/lib/wine/aarch64-windows/ && rm -rf /tmp/fex
