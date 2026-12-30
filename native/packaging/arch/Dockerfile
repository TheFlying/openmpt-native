# There is no official image for ARM, so import-arm-image.sh creates one
ARG BASE=archlinux:base-devel
FROM $BASE

# The ARM image is meant for real computers: it comes without keys but with a kernel, which containers do not need
RUN if [ -f /usr/share/pacman/keyrings/archlinuxarm.gpg ]; then \
	pacman-key --init && pacman-key --populate archlinuxarm \
	&& pacman -Rdd --noconfirm $(pacman -Qq | grep -E '^(linux-aarch64|linux-firmware.*|mkinitcpio.*)$'); fi

# QEMU does not support the sandbox of pacman. The SoundFont (145 MB) is only needed to run the program.
COPY PKGBUILD /tmp/
RUN sed -i 's/^#\?DisableSandbox.*//; /^\[options\]/a DisableSandbox' /etc/pacman.conf && . /tmp/PKGBUILD \
	&& pacman -Syu --noconfirm --needed base-devel "${makedepends[@]}" $(printf '%s\n' "${depends[@]}" | grep -v '^soundfont-') \
	&& yes | pacman -Scc > /dev/null
