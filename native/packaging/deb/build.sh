# Included by in-container.sh
folder=$PWD/package
install_program "$folder"
install -Dm644 source/LICENSE "$folder/usr/share/doc/openmpt-linux/copyright"

# Finds the packages of the libraries. The tool only works next to a file named debian/control.
mkdir debian
touch debian/control
libraries=$(dpkg-shlibdeps -O "$folder/usr/lib/openmpt-linux/openmpt-native" | sed -n 's/^shlibs:Depends=//p')
[ -n "$libraries" ]

architecture=$(dpkg --print-architecture)
mkdir "$folder/DEBIAN"
cat > "$folder/DEBIAN/control" <<X
Package: openmpt-linux
Version: $VERSION+$REVISION-1
Architecture: $architecture
Maintainer: TheFlying <12970508+TheFlying@users.noreply.github.com>
Installed-Size: $(du -sk --exclude DEBIAN "$folder" | cut -f1)
Depends: $libraries, hicolor-icon-theme
Recommends: fluid-soundfont-gm, qt6-wayland
Section: sound
Priority: optional
Homepage: https://github.com/TheFlying/openmpt-native
Description: Unofficial native Linux version of the OpenMPT music tracker
 Opens and edits MOD, S3M, XM, IT and MPTM modules, without Wine.
 .
 Imported MIDI files need a SoundFont, such as fluid-soundfont-gm.
X
dpkg-deb --root-owner-group --build "$folder" "/out/openmpt-linux_$VERSION+$REVISION-1_$architecture.deb"
