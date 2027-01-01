# The oldest system that the AppImage runs on
FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
	build-essential ca-certificates cmake curl desktop-file-utils file fluid-soundfont-gm git libegl-dev libgl-dev libmpg123-dev \
	libogg-dev libpulse-dev libtbb-dev libvorbis-dev libxcb1-dev ninja-build patchelf pkg-config python3 qt6-base-dev qt6-wayland squashfs-tools zlib1g-dev \
	&& rm -rf /var/lib/apt/lists/*
ARG ARCH
COPY tools.sha256 get-tools.sh /tmp/
RUN bash /tmp/get-tools.sh "$ARCH"
