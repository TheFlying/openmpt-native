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

Works: the main window with the original menus and status bar, opening modules,
the pattern editor (display, cursor, note entry, undo, mouse, scrolling),
playback through OpenMPT's own PulseAudio output (also works with PipeWire),
the time-stretch calculator, light and dark mode.

Not there yet:

* The tool bar, the tree on the left and the panel above the pattern editor.
  `app/PatternControls.cpp` stands in for that panel without showing anything.
* The General, Samples, Instruments and Comments tabs.
* MIDI, plugin editors, most settings pages, autosave, resizable dialogs, the
  start screen and the crash handler. `app/NotPorted.cpp` lists the missing
  functions; reaching one shows a message instead of doing anything.
* Fractional display scaling has not been tested.
* The look approximates Windows 10. It has not been compared with Windows.

Dark mode keeps its own set of pattern colours ("Display Dark Mode" in
mptrack.ini), so the normal colours are not changed.

## Build

Needs Qt 6, CMake, Python 3 and the development files of zlib, libmpg123, ogg,
vorbis and libpulse. In the repository root:

    make
    cmake -S native -B native/build
    cmake --build native/build
    ctest --test-dir native/build
    native/build/openmpt-native test/test.xm          # add --dark for dark mode

`--help` lists the options for checks. `--playtest` needs a sound server and is
not part of ctest.
