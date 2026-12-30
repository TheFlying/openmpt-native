# There is no official image for ARM, so import-arm-image.sh creates one
ARG BASE=archlinux:base-devel
FROM $BASE
# QEMU does not support the sandbox of pacman. The SoundFont (145 MB) is only needed to run the program.
COPY PKGBUILD /tmp/
RUN sed -i 's/^#\?DisableSandbox.*/DisableSandbox/; /^\[options\]/a DisableSandbox' /etc/pacman.conf && . /tmp/PKGBUILD \
	&& pacman -Syu --noconfirm --needed base-devel "${makedepends[@]}" $(printf '%s\n' "${depends[@]}" | grep -v '^soundfont-') \
	&& yes | pacman -Scc > /dev/null
