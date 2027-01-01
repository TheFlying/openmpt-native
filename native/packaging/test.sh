#!/bin/bash
# Installs a package on clean systems, starts the program there with a MIDI file and checks that it finds sounds for it.
#
# Android packages for x86_64 start in an emulator (needs /dev/kvm), those for aarch64 are only looked at.
#
# Usage: test.sh appimage|arch|deb|rpm|android [x86_64|aarch64]
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")"
root=$(readlink -f ../..)
format=$1
arch=${2:-$(uname -m)}
packages=$root/native/build/packages
commit=${COMMIT:-$(git -C "$root" rev-parse --short=9 HEAD)}
apt="export DEBIAN_FRONTEND=noninteractive; apt-get update -qq && apt-get install -y -qq"
case $format in
	appimage)
		package=$(ls "$packages"/OpenMPT-*"$commit-$arch.AppImage")
		# What every desktop has. The AppImage relies on it, because these libraries belong to the drivers or the settings of the system.
		install="$apt libegl1 libfontconfig1 libfribidi0 libgl1 libharfbuzz0b libx11-xcb1 > /dev/null && install -m755 \$package /usr/bin/openmpt-linux && export APPIMAGE_EXTRACT_AND_RUN=1"
		systems=(ubuntu:22.04 debian:trixie-slim ubuntu:26.04) ;;
	deb)
		package=$(ls "$packages"/openmpt-linux_*"$commit"-1_"$([ "$arch" = x86_64 ] && echo amd64 || echo arm64)".deb)
		install="$apt \$package > /dev/null"
		systems=(debian:bookworm-slim debian:trixie-slim ubuntu:24.04 ubuntu:26.04) ;;
	rpm)
		package=$(ls "$packages"/openmpt-linux-*"$commit"*."$arch.rpm")
		install="dnf install -y -q \$package > /dev/null"
		systems=(fedora:44 fedora:45) ;;
	arch)
		package=$(ls "$packages"/openmpt-linux-git-*"$commit-1-$arch".pkg.tar.*)
		install="pacman -U --noconfirm \$package > /dev/null"
		systems=("openmpt-package-arch:$arch") ;;
	android)
		package=$(ls "$packages"/OpenMPT-*"$commit-android-$arch.apk") ;;
esac

if [ "$(wc -l <<< "$package")" != 1 ] || [ ! -f "$package" ]; then
	echo "Expected exactly one package, not: $package" >&2
	exit 1
fi
results=$root/native/build/packages/test-$format-$arch
rm -rf "$results"
python3 ../test/make_midi.py "$results" > /dev/null
rm -r "$results/soundfonts"  # The one that comes with the package has to be found
if [ "$format" = android ]; then
	docker build -q -t openmpt-emulator android/emulator
	options=()
	[ "$arch" != x86_64 ] || options=(--device /dev/kvm)
	docker run --rm "${options[@]}" -e ARCH="$arch" -e owner="$(id -u):$(id -g)" -v "$package:/app.apk:ro" -v "$results:/results" openmpt-emulator bash /test.sh
	exit
fi
for system in "${systems[@]}"; do
	name=${system//[:\/]/-}
	echo "== $system"
	docker run --rm --platform "linux/$([ "$arch" = x86_64 ] && echo amd64 || echo arm64)" -v "$package:/tmp/${package##*/}:ro" -v "$results:/results" \
		-e package="/tmp/${package##*/}" -e name="$name" -e owner="$(id -u):$(id -g)" -e install="$install" "$system" bash -euc '
			trap "chown -R $owner /results" EXIT
			eval "$install"
			export QT_QPA_PLATFORM=offscreen PULSE_SERVER=none: XDG_CONFIG_HOME=/tmp/config HOME=/tmp
			timeout 300 openmpt-linux --picture "/results/$name.png" /results/test.mid
			test -s "/results/$name.png"
			grep -a "^Midi0=.*sf2" /tmp/config/OpenMPT/mptrack.ini'
done
