# The oldest Fedora that the package can be installed on
FROM fedora:44
RUN dnf install -y --setopt=install_weak_deps=False cmake gcc-c++ git-core libatomic libogg-devel libvorbis-devel libxcb-devel mpg123-devel ninja-build \
	pulseaudio-libs-devel python3 qt6-qtbase-devel rpm-build tbb-devel zlib-ng-compat-devel \
	&& dnf clean all
