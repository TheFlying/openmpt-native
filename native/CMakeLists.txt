# Native Linux build of the OpenMPT tracker (work in progress).
cmake_minimum_required(VERSION 3.20)
project(openmpt-native C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

set(ANDROID_VERSION_CODE 1 CACHE STRING "Number that gets higher with every version")
set(ANDROID_VERSION_NAME 1.33 CACHE STRING "Version shown by Android")
option(NATIVE_TESTS "Include the checks that operate the program (--selftest, --patterntest...)" ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
get_filename_component(ROOT ${CMAKE_CURRENT_SOURCE_DIR} DIRECTORY)

if(ANDROID)
	set(NATIVE_TESTS OFF)
	include(android/Libraries.cmake)
else()
	find_package(PkgConfig REQUIRED)
	pkg_check_modules(CODECS REQUIRED IMPORTED_TARGET zlib libmpg123 ogg vorbis vorbisfile)
	pkg_check_modules(TBB REQUIRED IMPORTED_TARGET tbb)  # Parallel algorithms of the C++ library
	pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb)  # Windows of plugins
	pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse libpulse-simple)
	set(LIBRARIES PkgConfig::CODECS PkgConfig::PULSE PkgConfig::TBB)
	set(APP_LIBRARIES atomic PkgConfig::XCB)
endif()
set(RESOURCES ${CMAKE_CURRENT_BINARY_DIR}/resources.cpp)
file(GLOB_RECURSE RESOURCE_FILES ${ROOT}/mptrack/res/*)
add_custom_command(OUTPUT ${RESOURCES}
	COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/rc2cpp.py ${ROOT}/mptrack/mptrack.rc ${ROOT}/mptrack/resource.h ${RESOURCES}
	DEPENDS tools/rc2cpp.py ${RESOURCE_FILES} ${ROOT}/mptrack/mptrack.rc ${ROOT}/mptrack/resource.h
	VERBATIM)

set_source_files_properties(${RESOURCES} PROPERTIES COMPILE_OPTIONS -fno-lto)  # Link-time optimisation loses the files embedded by the assembler

# The few original files that assume Windows data sizes, see tools/adapt.py. The originals stay as they are.
set(ADAPTED ${CMAKE_CURRENT_BINARY_DIR}/adapted)
set(ADAPT ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/adapt.py ${ROOT} ${ADAPTED})
execute_process(COMMAND ${ADAPT} COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS tools/adapt.py)
file(GLOB_RECURSE ADAPTED_SOURCES ${ADAPTED}/*.cpp)
add_custom_target(adapt COMMAND ${ADAPT} VERBATIM)

# Engine, original
file(GLOB ENGINE ${ROOT}/common/*.cpp ${ROOT}/soundlib/*.cpp ${ROOT}/soundlib/plugins/*.cpp ${ROOT}/soundlib/plugins/dmo/*.cpp
	${ROOT}/sounddsp/*.cpp ${ROOT}/unarchiver/*.cpp ${ROOT}/misc/*.cpp ${ROOT}/src/openmpt/*/*.cpp ${ROOT}/tracklib/*.cpp
	${ROOT}/include/pitch-detection/src/*.cpp)
set_source_files_properties(${ADAPTED}/mptrack/plugins/MidiInOut.cpp PROPERTIES INCLUDE_DIRECTORIES ${ROOT}/mptrack/plugins)
list(REMOVE_ITEM ENGINE ${ROOT}/soundlib/plugins/PluginManager.cpp)
set_source_files_properties(${ADAPTED}/soundlib/plugins/PluginManager.cpp PROPERTIES INCLUDE_DIRECTORIES ${ROOT}/soundlib/plugins)
foreach(name SoundDevicePulseaudio SoundDevicePulseSimple)
	list(REMOVE_ITEM ENGINE ${ROOT}/src/openmpt/sounddevice/${name}.cpp)
	set_source_files_properties(${ADAPTED}/openmpt/sounddevice/${name}.cpp PROPERTIES INCLUDE_DIRECTORIES ${ROOT}/src/openmpt/sounddevice)
endforeach()

# User interface, original
set(TRACKER ColourEdit.cpp KeyConfigDlg.cpp Mpdlgs.cpp Mod2wave.cpp OPLInstrDlg.cpp PlugNotFoundDlg.cpp CloseMainDialog.cpp Autotune.cpp CleanupSong.cpp MoveFXSlotDialog.cpp SampleGenerator.cpp SampleTrimmer.cpp ScaleEnvPointsDlg.cpp tuningRatioMapWnd.cpp
	view_com.cpp SampleEditorDialogs.cpp SampleConfigDlg.cpp MIDIMacroDialog.cpp Ctrl_com.cpp Ctrl_gen.cpp Ctrl_ins.cpp Ctrl_pat.cpp Ctrl_smp.cpp ColorPickerButton.cpp View_gen.cpp
	AppendModule.cpp CDecimalSupport.cpp CImageListEx.cpp CommandSet.cpp DialogBase.cpp Draw_pat.cpp EffectInfo.cpp Globals.cpp HighDPISupport.cpp Image.cpp InputHandler.cpp
	PatternClipboard.cpp
	PatternEditorDialogs.cpp PatternFont.cpp PatternGotoDialog.cpp PluginComboBox.cpp Childfrm.cpp PSRatioCalc.cpp ProgressDialog.cpp Reporting.cpp Settings.cpp Mainbar.cpp MidiTransformer.cpp ModDocTemplate.cpp MPTHacks.cpp
	ModConvert.cpp Modedit.cpp MIDIMapping.cpp PatternFindReplace.cpp MPTrackUtil.cpp EffectVis.cpp
	StreamEncoderSettings.cpp Undo.cpp View_pat.cpp VstPresets.cpp
	DefaultVstEditor.cpp ResizableDialog.cpp plugins/LFOPluginEditor.cpp plugins/MidiInOut.cpp plugins/MidiInOutEditor.cpp)
list(TRANSFORM TRACKER PREPEND ${ROOT}/mptrack/)

set(NATIVE mfc/gdiqt.cpp mfc/lists.cpp mfc/mfcqt.cpp mfc/NativeDialog.cpp mfc/panels.cpp mfc/sheet.cpp mfc/trackercompat.cpp mfc/tree.cpp mfc/win32qt.cpp)

add_library(engine STATIC ${ENGINE})
add_library(tracker OBJECT ${TRACKER} ${ADAPTED_SOURCES})
qt_add_executable(openmpt-native MANUAL_FINALIZATION $<TARGET_OBJECTS:tracker> ${RESOURCES} ${NATIVE} app/main.cpp app/AppNative.cpp app/VstNative.cpp app/WineBridge.cpp app/NotPorted.cpp)
target_link_libraries(openmpt-native PRIVATE engine Qt6::Widgets ${APP_LIBRARIES} ${CMAKE_DL_LIBS})
if(NATIVE_TESTS)
	find_package(Qt6 REQUIRED COMPONENTS Test)
	target_sources(openmpt-native PRIVATE app/BarTest.cpp app/MidiTest.cpp app/BankTest.cpp app/ExportTest.cpp app/PanelTest.cpp app/PatternTest.cpp app/SettingsTest.cpp app/VstTest.cpp)
	target_link_libraries(openmpt-native PRIVATE Qt6::Test)
	target_compile_definitions(openmpt-native PRIVATE NATIVE_TESTS)
endif()

foreach(target engine tracker openmpt-native)
	add_dependencies(${target} adapt)
	target_compile_definitions(${target} PRIVATE MODPLUG_TRACKER MPT_WITH_MFC MPT_WITH_VST MPT_WITH_ZLIB MPT_WITH_MPG123 MPT_WITH_OGG MPT_WITH_VORBIS MPT_WITH_VORBISFILE
		MPT_WITH_PULSEAUDIO MPT_WITH_PULSEAUDIOSIMPLE)
	target_include_directories(${target} PRIVATE ${ADAPTED} mfc ${ROOT} ${ROOT}/src ${ROOT}/common ${ROOT}/soundlib ${ROOT}/mptrack ${ROOT}/mptrack/plugins ${ROOT}/include ${ROOT}/include/SignalsmithStretch ${ROOT}/include/pitch-detection/include)
	target_compile_options(${target} PRIVATE $<IF:$<VERSION_LESS:$<CXX_COMPILER_VERSION>,13>,-fpermissive,-Wno-changes-meaning> -fno-strict-aliasing -fno-delete-null-pointer-checks)  # MFC allows GetSafeHwnd() without a window
	target_link_libraries(${target} PRIVATE ${LIBRARIES})
endforeach()
target_precompile_headers(engine PRIVATE mfc/stdafx.h)
target_precompile_headers(tracker PRIVATE mfc/stdafx.h)

target_compile_definitions(openmpt-native PRIVATE MPTRACK_RES="${ROOT}/mptrack/res")

if(ANDROID)
	target_sources(openmpt-native PRIVATE android/Android.cpp android/Wine.cpp)
	include(android/Package.cmake)
	return()
endif()

# The program looks for its own files next to the executable, so it gets a folder of its own
include(GNUInstallDirs)
set(ICON ${CMAKE_CURRENT_BINARY_DIR}/openmpt-linux.png)
execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/packaging/icon.py ${ROOT}/mptrack/res/MPTRACK.ICO ${ICON} COMMAND_ERROR_IS_FATAL ANY)
install(TARGETS openmpt-native DESTINATION ${CMAKE_INSTALL_LIBDIR}/openmpt-linux)
install(CODE "file(MAKE_DIRECTORY \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}\")
	file(CREATE_LINK ../${CMAKE_INSTALL_LIBDIR}/openmpt-linux/openmpt-native \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/openmpt-linux\" SYMBOLIC)")
install(DIRECTORY ${ROOT}/packageTemplate/extraKeymaps DESTINATION ${CMAKE_INSTALL_LIBDIR}/openmpt-linux)
install(FILES packaging/openmpt-linux.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/openmpt-linux.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
install(FILES ${ICON} DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
install(FILES ${ROOT}/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/openmpt-linux)

if(NOT NATIVE_TESTS)
	return()
endif()
enable_testing()
set(SONG ${CMAKE_CURRENT_BINARY_DIR}/song.mod)
add_test(NAME song COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/make_song.py ${SONG} ${SONG}.txt)
add_test(NAME dialog COMMAND openmpt-native --selftest ${ROOT}/test/test.xm)
add_test(NAME patterns COMMAND openmpt-native --patterntest ${SONG})
add_test(NAME panel_samples COMMAND openmpt-native --paneltest ${SONG})
add_test(NAME panel_instruments COMMAND openmpt-native --paneltest ${ROOT}/test/test.xm)
add_test(NAME bars COMMAND openmpt-native --bartest ${SONG})
set(MIDI ${CMAKE_CURRENT_BINARY_DIR}/testmidi)
add_test(NAME midi_file COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/make_midi.py ${MIDI})
add_test(NAME midi COMMAND openmpt-native --miditest ${MIDI}/test.mid)
set_tests_properties(midi_file PROPERTIES FIXTURES_SETUP midi)
set_tests_properties(midi PROPERTIES FIXTURES_REQUIRED midi
	ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PULSE_SERVER=none:;XDG_CONFIG_HOME=${MIDI};XDG_DATA_HOME=${MIDI}")
foreach(name song midi)
	set(EXPORT ${CMAKE_CURRENT_BINARY_DIR}/testexport_${name})
	add_test(NAME export_${name} COMMAND openmpt-native --pictures ${EXPORT} --exporttest $<IF:$<STREQUAL:${name},song>,${SONG},${MIDI}/test.mid>)
	add_test(NAME export_${name}_file COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/check_midi.py ${EXPORT}/export.mid 41 42)
	set_tests_properties(export_${name} PROPERTIES FIXTURES_SETUP export_${name} FIXTURES_REQUIRED "$<IF:$<STREQUAL:${name},song>,song,midi>"
		ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PULSE_SERVER=none:;XDG_CONFIG_HOME=${EXPORT};XDG_DATA_HOME=${MIDI}")
	set_tests_properties(export_${name}_file PROPERTIES FIXTURES_REQUIRED export_${name})
endforeach()
# The same plugin with and without its own window
set(PLUGINS ${CMAKE_CURRENT_BINARY_DIR}/testplugins)
foreach(plugin TestWindow TestSliders)
	add_library(${plugin} MODULE test/testplugin.cpp)
	target_include_directories(${plugin} PRIVATE ${ROOT} ${ROOT}/src ${ROOT}/mptrack/plugins)
	target_link_libraries(${plugin} PRIVATE PkgConfig::XCB)
	set_target_properties(${plugin} PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${PLUGINS})
endforeach()
target_compile_definitions(TestSliders PRIVATE NO_EDITOR)
add_test(NAME plugins COMMAND openmpt-native --vsttest ${SONG})
set_tests_properties(plugins PROPERTIES FIXTURES_REQUIRED song
	ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PULSE_SERVER=none:;XDG_CONFIG_HOME=${PLUGINS}/config;XDG_DATA_HOME=${PLUGINS}/config;NATIVE_TEST_PLUGINS=${PLUGINS}")
add_test(NAME settings COMMAND openmpt-native --settingstest ${SONG})
foreach(test dialog patterns panel_samples panel_instruments bars settings)
	set(CONFIG ${CMAKE_CURRENT_BINARY_DIR}/testconfig/${test})  # The tests can run at the same time
	set_tests_properties(${test} PROPERTIES FIXTURES_REQUIRED song
		ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PULSE_SERVER=none:;XDG_CONFIG_HOME=${CONFIG};XDG_DATA_HOME=${CONFIG}")
endforeach()
set_tests_properties(song PROPERTIES FIXTURES_SETUP song)
