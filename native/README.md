# OpenMPT tracker, native Linux build (work in progress)

Goal: the OpenMPT tracker as a native Linux amd64 program, without Wine.

## Route

The original `mptrack/` sources stay as they are and are compiled against
`mfc/`, a small native implementation of the Win32 / MFC interface on top of
Qt 6. Dialog layouts are compiled directly from `mptrack/mptrack.rc`.
This keeps the original behaviour, and makes it possible to keep merging new
OpenMPT versions, because the original files do not have to be changed.

`tools/adapt.py` makes small exact text replacements in copies of a handful of
original files at build time, for Windows assumptions and for parts that are
not ported yet. The build stops if one of them no longer fits.

## State

Works: the main window with the original menus, tool bar and status bar, the
tree with the songs and the instrument library, opening modules,
the General, Patterns, Samples, Instruments and Comments tabs with their
original upper and lower halves, among them the order list, the pattern editor,
the sample editor, the envelope editor and the sample map,
playback through OpenMPT's own PulseAudio output (also works with PipeWire),
the settings window with all pages except the one for updates, saving
automatically, the time-stretch calculator, VST 2 plugins with their windows,
light and dark mode.

Not there yet:

* The tabs are complete, but only their main functions have been tested.
  Commands that open a dialog which is not ported yet show a message instead.
* MIDI devices, the start screen and the crash handler. `app/NotPorted.cpp` lists the missing
  functions; reaching one shows a message instead of doing anything.
* The check for updates and its settings page are left out, because it only
  offers versions for Windows. The page for MIDI has no devices yet.
* Imported MIDI files need a SoundFont, as Windows has one of its own. The
  first one found in `soundfonts` or `sounds/sf2` below `~/.local/share` or
  `/usr/share` is used, `default.sf2` before others.
* The instrument library lists mounted folders instead of drives. Sound banks
  (DLS, SF2) in the tree have not been tested.
* Fractional display scaling has not been tested.
* The look approximates Windows 10. It has not been compared with Windows.

Dark mode keeps its own set of pattern colours ("Display Dark Mode" in
mptrack.ini), so the normal colours are not changed.

## Build

Needs Qt 6, CMake, Python 3 and the development files of zlib, libmpg123, ogg,
vorbis, libpulse, libxcb and oneTBB. In the repository root:

    make
    cmake -S native -B native/build
    cmake --build native/build
    ctest --test-dir native/build
    native/build/openmpt-native test/test.xm          # add --dark for dark mode

`--help` lists the options for checks. `--playtest` needs a sound server and is
not part of ctest.

## Windows plugins

VST 2 plugins for Linux work directly. [yabridge](https://github.com/robbert-vdh/yabridge)
makes Windows plugins (VST 2, 64 bit) available as Linux plugins through
Wine. The tracker itself does not use Wine. On Arch Linux:

    sudo pacman -S wine
    yay -S yabridge-wine10-git yabridgectl-wine10-git
    yabridgectl add ~/.wine/drive_c/path/to/plugins
    yabridgectl sync

Then "Scan Folder..." in the plugin manager (View menu) with `~/.vst/yabridge`.

The released yabridge 5.1.1 does not pass on mouse clicks with Wine 9.22 and
newer once a plugin window was moved. The branch `new-wine10-embedding`, which
the packages above are made of, works with Wine 11.23. On a Wayland desktop,
plugins appear in a window of their own next to the one with the menu.
VST 3 plugins are not supported, as in OpenMPT for Windows.

## Android

The same program runs on Android tablets and Chromebooks with Android 9 or later
(ARM64 and x86_64), through Qt for Android. It is meant for devices with a
keyboard and a mouse or touchpad. `native/android` contains what differs: sound
through AAudio, title bars for dialogs, unpacking of fonts and a small
SoundFont, and the package. On the first start, Android asks for access to all
files, which the file dialogs need.

VST 2 plugins for 64-bit Windows work there without their own windows: the
tracker shows a slider for each parameter. Choose the `.dll` file with "New
Plugin" in the plugin manager. The package contains parts of
[Wine for Android](https://github.com/GameNative/proton-wine/releases/tag/proton-11.0-3-20261229)
(LGPL) for this, and on ARM64 [FEX](https://github.com/FEX-Emu/FEX) (MIT), which
translates the plugins for the processor. `native/bridge` is the program that runs
inside of Wine and connects a plugin to the tracker. This is new and has only been
tried with a small test plugin, so save before adding a plugin. Plugins that need a
graphics card, a login window or an installer will often not work.

Plugins for Linux, 32-bit plugins, VST 3 and MIDI devices do not work there.
Android can end programs in the background, so save before switching to other
programs for long.

## Packages

`cmake --install` puts the program into a folder of its own, with a link in
`bin`, a menu entry and an icon. `-DNATIVE_TESTS=OFF` leaves out the checks.

`packaging/build.sh` builds the last commit in a container, for this or another
processor, and `packaging/test.sh` starts the result on clean systems. Both only
need Docker, and QEMU for another processor:

    native/packaging/build.sh appimage            # or arch, deb, rpm, android, all
    native/packaging/build.sh all aarch64
    native/packaging/test.sh appimage

The packages end up in `native/build/packages`. On GitHub, the workflow "Linux
packages" does the same for x86_64 and aarch64 after each push. "Run workflow"
builds selected packages, and puts them into a release if a tag is entered.
Publishing a release without files on the website builds and attaches all of
them. The files of releases are signed by GitHub, and can be checked with
`gh attestation verify FILE --repo TheFlying/openmpt-native`.

Android packages from GitHub are signed with a permanent key, so that Android
installs new versions over old ones. It is in the secrets `ANDROID_KEY` and
`ANDROID_KEY_PASSWORD` of the repository. Packages built elsewhere get a
temporary key. They need an uninstall first, which deletes the settings.

`packaging/arch/PKGBUILD` can also be used on its own with `makepkg`.
