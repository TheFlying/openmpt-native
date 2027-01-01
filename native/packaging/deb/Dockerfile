# The oldest system that the package can be installed on
FROM debian:bookworm-slim
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
	build-essential cmake dpkg-dev git libmpg123-dev libogg-dev libpulse-dev libtbb-dev libvorbis-dev libxcb1-dev ninja-build pkg-config python3 \
	qt6-base-dev zlib1g-dev \
	&& rm -rf /var/lib/apt/lists/*
