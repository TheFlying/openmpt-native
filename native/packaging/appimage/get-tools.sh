#!/bin/bash
# Downloads the tools that create AppImages. Fixed versions, checked against tools.sha256.
set -euo pipefail

arch=$1
github=https://github.com
mkdir -p /opt/appimage
cd /opt/appimage
curl -fsSL --retry 5 -o "linuxdeploy-$arch" "$github/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-$arch.AppImage"
curl -fsSL --retry 5 -o "linuxdeploy-plugin-qt-$arch" "$github/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-$arch.AppImage"
curl -fsSL --retry 5 -o "appimagetool-$arch" "$github/AppImage/appimagetool/releases/download/1.9.1/appimagetool-$arch.AppImage"
curl -fsSL --retry 5 -o "runtime-$arch" "$github/AppImage/type2-runtime/releases/download/20251108/runtime-$arch"
grep -- "-$arch\$" /tmp/tools.sha256 | sha256sum -c -

# Containers have no FUSE, and QEMU does not recognise AppImages, so they are unpacked. The file system follows the last section header.
for tool in linuxdeploy linuxdeploy-plugin-qt appimagetool; do
	offset=$(LC_ALL=C readelf -h "$tool-$arch" | awk '/Start of section headers/ {start = $5} /Size of section headers/ {size = $5} /Number of section headers/ {count = $5} END {print start + size * count}')
	unsquashfs -q -n -o "$offset" -d "$tool" "$tool-$arch" > /dev/null
	chmod -R a+rX "$tool"
	rm "$tool-$arch"
	printf '#!/bin/sh\nexec /opt/appimage/%s/AppRun "$@"\n' "$tool" > "/usr/local/bin/$tool"
	chmod 755 "/usr/local/bin/$tool"
done
mv "runtime-$arch" runtime
