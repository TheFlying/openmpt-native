
README
======
**VERY IMPORTANT!** This is __**NOT**__ an OFFICIAL port of OpenMPT to Linux! As such, parity between both the official Windows version and this version may not be complete! You have been warned. Some features may be implemented differently, or not implemented at all, which is why this project is still very much a work in progress. Plans to implement **yabridge** for Windows VSTs are planned in the future.

Building this version yourself
==============================

This version does not use Visual Studio, MFC or Wine. It builds with GCC, CMake
and Qt 6 on x86_64 and ARM64. If you only want to run it, the
[releases](https://github.com/TheFlying/openmpt-native/releases) have finished
packages.

### 1. Install what the build needs

Debian 12, Ubuntu 22.04 or newer:

    sudo apt install build-essential cmake git ninja-build pkg-config python3 qt6-base-dev libegl-dev libgl-dev libmpg123-dev libogg-dev libpulse-dev libtbb-dev libvorbis-dev libxcb1-dev zlib1g-dev

Fedora 44 or newer:

    sudo dnf install cmake gcc-c++ git ninja-build python3 qt6-qtbase-devel libatomic libogg-devel libvorbis-devel libxcb-devel mpg123-devel pulseaudio-libs-devel tbb-devel zlib-ng-compat-devel

Arch Linux:

    sudo pacman -S --needed base-devel cmake git ninja python qt6-base libogg libpulse libvorbis libxcb mpg123 onetbb zlib

### 2. Build and start it

    git clone https://github.com/TheFlying/openmpt-native.git
    cd openmpt-native
    cmake -S native -B native/build -G Ninja
    cmake --build native/build
    native/build/openmpt-native

Add `--dark` to the last line for dark mode. The warning "Using MFC with
unsupported compiler" appears many times during the build and is harmless. The `Makefile` in the main folder is
only for libopenmpt and openmpt123, not for the tracker. If the computer runs out
of memory, build fewer files at once with `cmake --build native/build -j 2`.

MIDI files need a SoundFont to be heard. It is in the package `fluid-soundfont-gm`
(Debian, Ubuntu, Fedora) or `soundfont-fluid` (Arch Linux).

### 3. Install it (optional)

    sudo cmake --install native/build

This adds the command `openmpt-linux` and a menu entry, in `/usr/local`. To remove
it again:

    sudo xargs -d '\n' rm < native/build/install_manifest.txt
    sudo rm -r /usr/local/bin/openmpt-linux /usr/local/lib*/openmpt-linux /usr/local/share/licenses/openmpt-linux

### Packages and Android

With Docker, one command builds the last commit as a package, without installing
anything from step 1. The result is in `native/build/packages`.

    native/packaging/build.sh appimage            # or deb, rpm, arch
    native/packaging/build.sh android aarch64     # tablets and most other devices
    native/packaging/build.sh android x86_64      # many Chromebooks, emulators

The Android build downloads several gigabytes, and accepts Google's
[licence terms](https://developer.android.com/studio/terms) for its tools. An app
you build yourself has another signature than the releases, so Android asks you to
uninstall the one before first, which deletes its settings.

[native/README.md](native/README.md) explains how this version works, what is
missing, and how to run the checks.


OpenMPT and libopenmpt
======================

This repository contains OpenMPT, a free Windows/Wine-based
[tracker](https://en.wikipedia.org/wiki/Music_tracker) and libopenmpt,
a library to render tracker music (MOD, XM, S3M, IT MPTM and dozens of other
legacy formats) to a PCM audio stream. libopenmpt is directly based on OpenMPT,
offering the same playback quality and format support, and development of the
two happens in parallel.


License
-------

The OpenMPT/libopenmpt project is distributed under the *BSD-3-Clause* License.
See [LICENSE](LICENSE) for the full license text.

Files below the `include/` (external projects) and `contrib/` (related assets
not directly considered integral part of the project) folders may be subject to
other licenses. See the respective subfolders for license information. These
folders are not distributed in all source packages, and in particular they are
not distributed in the Autotools packages.


How to compile
--------------


### OpenMPT

This is about the original program for Windows. For Linux and Android, see
[above](#building-this-version-yourself).

 -  Supported Visual Studio versions:

     -  Visual Studio 2019, and 2022 Community/Professional/Enterprise

        To compile the project, open `build/vsVERSIONwin7/OpenMPT.sln` (VERSION
        being 2019, or 2022) and hit the compile button. Other target systems
        can be found in the `vs2019*`, and `vs2022*` sibling folders.

        Note that you have to build the `PluginBridge` and `PluginBridgeLegacy`
        projects manually for architectures other than the one you are building
        OpenMPT for, as Visual Studio only builds one architecture configuration
        at a time.

        Please note that we do not support building with a later Visual Studio
        installation with an earlier compiler version. This is because, while
        later Visual Studio versions allow installing earlier compilers to be
        available via the later version's environment, in this configuration,
        the earlier compiler will still use the later C and C++ runtime's
        headers and implementation, which significantly increases the matrix of
        possible configurations to test.

     -  Visual Studio 2017 XP targeting toolset

 -  OpenMPT requires the compile host system to be Windows 8.1 (or later) on
    amd64 for VS2019 and VS2017, Windows 10 (or later) on amd64 for VS2022, or
    Windows 11 (or later) ARM64.

 -  In order to build OpenMPT for Windows XP, the Visual Studio 2017 XP 
    targeting toolset as well as the Windows 8.1 SDK need to be installed. The
    SDK is optionally included with Visual Studio 2017.

 -  Microsoft Foundation Classes (MFC) are required to build OpenMPT.


### libopenmpt and openmpt123

See [Dependencies](doc/libopenmpt/dependencies.md) and
[Getting Started](doc/libopenmpt/gettingstarted.md).


Contributing to OpenMPT/libopenmpt
----------------------------------


See [contributing](doc/contributing.md).

