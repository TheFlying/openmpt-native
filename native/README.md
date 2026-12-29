# OpenMPT tracker, native Linux build (work in progress)

Goal: the OpenMPT tracker as a native Linux amd64 program, without Wine.

## Route

The original `mptrack/` sources stay as they are and are compiled against
`mfc/`, a small native implementation of the Win32 / MFC interface on top of
Qt 6. Dialog layouts are compiled directly from `mptrack/mptrack.rc`.
This keeps the original behaviour, and makes it possible to keep merging new
OpenMPT versions, because the original files do not have to be changed.

## State

* `mptrack/PSRatioCalc.cpp` and `mptrack/CDecimalSupport.cpp` compile unmodified
  and run against the real OpenMPT engine.
* All dialog layouts can be drawn, but only the time-stretch calculator works.
* `app/DialogBaseNative.cpp` replaces `mptrack/DialogBase.cpp` for now, so
  global keyboard shortcuts and tooltips do not work in dialogs yet.
* Control appearance is an approximation of Windows 10. It has not been
  compared with screenshots from Windows.

## Build

Needs Qt 6, CMake, Python 3 and the development files of zlib, libmpg123, ogg
and vorbis. In the repository root:

    make
    cmake -S native -B native/build
    cmake --build native/build
    ctest --test-dir native/build
    native/build/openmpt-native test/test.xm          # add --dark for dark mode

`--render-all <directory>` saves a picture of every dialog layout.
