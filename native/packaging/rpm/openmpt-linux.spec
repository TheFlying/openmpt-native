# Built by build.sh, which also passes the version and the finished files
Name:           openmpt-linux
Version:        %{program_version}
Release:        %{program_revision}%{?dist}
Summary:        Unofficial native Linux version of the OpenMPT music tracker
License:        BSD-3-Clause
URL:            https://github.com/TheFlying/openmpt-native
Requires:       hicolor-icon-theme
Recommends:     fluid-soundfont-gm
Recommends:     qt6-qtwayland

%global debug_package %{nil}

%description
Opens and edits MOD, S3M, XM, IT and MPTM modules, without Wine.
Imported MIDI files need a SoundFont, such as fluid-soundfont-gm.

%install
cp -a %{program_files}/. %{buildroot}/

%files
%license /usr/share/licenses/openmpt-linux
/usr/bin/openmpt-linux
/usr/lib/openmpt-linux
/usr/share/applications/openmpt-linux.desktop
/usr/share/mime/packages/openmpt-linux.xml
/usr/share/icons/hicolor/256x256/apps/openmpt-linux.png
