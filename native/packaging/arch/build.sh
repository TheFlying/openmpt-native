# Included by in-container.sh
mkdir package
sed "s|git+\$url.git#branch=[a-z-]*|git+file:///src#commit=$COMMIT|" source/native/packaging/arch/PKGBUILD > package/PKGBUILD
grep -q "file:///src#commit" package/PKGBUILD
echo "options=(!debug)" >> package/PKGBUILD
cd package
# The packages are installed already, except for the SoundFont
CMAKE_BUILD_PARALLEL_LEVEL=$JOBS PKGDEST=/out PACKAGER="TheFlying <12970508+TheFlying@users.noreply.github.com>" makepkg --nodeps --noconfirm
