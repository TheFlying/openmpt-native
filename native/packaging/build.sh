#!/bin/bash
# Builds a package of the last commit in a container. GitHub runs this too, see .github/workflows/Linux-packages.yml.
#
# Usage: build.sh appimage|arch|deb|rpm|android|all [x86_64|aarch64]
# The packages end up in native/build/packages. Needs Docker, and QEMU (binfmt_misc) for the architecture of another computer.
# Android packages are signed with the key in ANDROID_KEY (a keystore in base64) and ANDROID_KEY_PASSWORD, or a temporary one.
# FRESH=1 downloads the build tools again instead of using the ones from the last time.
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")"
root=$(readlink -f ../..)
format=${1:?Usage: build.sh appimage|arch|deb|rpm|android|all [x86_64|aarch64]}
arch=${2:-$(uname -m)}
case $arch in
	x86_64) platform=linux/amd64 ;;
	aarch64) platform=linux/arm64 ;;
	*) echo "Unknown architecture: $arch" >&2; exit 1 ;;
esac
if [ "$format" = all ]; then
	for format in appimage arch deb rpm android; do "$0" "$format" "$arch"; done
	exit
fi
[ "$format" != android ] || platform=linux/amd64  # Google's tools only exist for this architecture
[ -f "$format/Dockerfile" ] || { echo "Unknown package: $format" >&2; exit 1; }
[ -z "$(git -C "$root" status --porcelain --untracked-files=no)" ] || echo "Note: changes that are not committed are left out." >&2

options=(--platform "$platform" --build-arg "ARCH=$arch")
[ -z "${FRESH:-}" ] || options+=(--no-cache)
if [ "$format" = arch ] && [ "$arch" = aarch64 ]; then
	options+=(--build-arg "BASE=$(arch/import-arm-image.sh)")
elif [ -n "${FRESH:-}" ]; then
	options+=(--pull)
fi
image=openmpt-package-$format:$arch
[ "$format" != android ] || image=openmpt-package-android
docker build "${options[@]}" -t "$image" "$format"

out=$root/native/build/packages
mkdir -p "$out"
docker run --rm --platform "$platform" --user "$(id -u):$(id -g)" -e HOME=/tmp -e ARCH="$arch" -e JOBS="${JOBS:-$(nproc)}" -e NEEDS_KEY -e ANDROID_KEY -e ANDROID_KEY_PASSWORD \
	-v "$root":/src:ro -v "$out":/out "$image" bash /src/native/packaging/in-container.sh "$format"
ls -l "$out"
