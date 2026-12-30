# Included by in-container.sh
app=$PWD/AppDir
install_program "$app"

# Imported MIDI files need a SoundFont, and an AppImage cannot ask the system to install one
install -Dm644 /usr/share/sounds/sf2/FluidR3_GM.sf2 "$app/usr/share/soundfonts/FluidR3_GM.sf2"
install -Dm644 /usr/share/doc/fluid-soundfont-gm/copyright "$app/usr/share/licenses/fluid-soundfont-gm/copyright"
mkdir -p "$app/apprun-hooks"
cat > "$app/apprun-hooks/openmpt.sh" <<'X'
export XDG_DATA_DIRS="${XDG_DATA_DIRS:-/usr/local/share:/usr/share}:$this_dir/usr/share"
unset QT_QPA_PLATFORMTHEME  # There are no theme plugins for this version of Qt
X

# Windows on Wayland. The Qt plugin of linuxdeploy does not know these for Qt 6.
plugins=$(qmake6 -query QT_INSTALL_PLUGINS)
mkdir -p "$app/usr/plugins" "$app/usr/lib"
cp -r "$plugins/wayland-shell-integration" "$plugins/wayland-decoration-client" "$app/usr/plugins/"
# linuxdeploy expects these on every desktop, but not all have them
for library in libOpenGL.so.0 libgpg-error.so.0; do
	cp -L "$(ldconfig -p | awk -v name="$library" '$1 == name {print $NF; exit}')" "$app/usr/lib/"
done

export QMAKE=/usr/bin/qmake6 NO_STRIP=1 EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqoffscreen.so"
linuxdeploy --appdir "$app" --deploy-deps-only "$app/usr/lib/openmpt-linux" --deploy-deps-only "$app/usr/plugins/wayland-shell-integration" \
	--deploy-deps-only "$app/usr/plugins/wayland-decoration-client" --desktop-file "$app/usr/share/applications/openmpt-linux.desktop" --plugin qt

# Qt looks for this next to the program, not next to the link in bin
rm "$app/usr/bin/qt.conf"
printf '[Paths]\nPrefix = ../..\nPlugins = plugins\n' > "$app/usr/lib/openmpt-linux/qt.conf"

appimagetool --no-appstream --runtime-file /opt/appimage/runtime "$app" "/out/OpenMPT-$VERSION-$REVISION-$ARCH.AppImage"
