# Native Linux build of the OpenMPT tracker (work in progress).
# Run "make" in the repository root first, this links the resulting engine library.
cmake_minimum_required(VERSION 3.20)
project(openmpt-native CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(PkgConfig REQUIRED)
pkg_check_modules(CODECS REQUIRED IMPORTED_TARGET zlib libmpg123 ogg vorbis vorbisfile)

get_filename_component(ROOT ${CMAKE_CURRENT_SOURCE_DIR} DIRECTORY)
set(DIALOGS ${CMAKE_CURRENT_BINARY_DIR}/dialogs.cpp)
add_custom_command(OUTPUT ${DIALOGS}
	COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/rc2cpp.py ${ROOT}/mptrack/mptrack.rc ${ROOT}/mptrack/resource.h ${DIALOGS}
	DEPENDS tools/rc2cpp.py ${ROOT}/mptrack/mptrack.rc ${ROOT}/mptrack/resource.h
	VERBATIM)

# Original, unmodified OpenMPT sources
set(ORIGINAL ${ROOT}/mptrack/PSRatioCalc.cpp ${ROOT}/mptrack/CDecimalSupport.cpp)

add_executable(openmpt-native ${ORIGINAL} ${DIALOGS} app/main.cpp app/DialogBaseNative.cpp mfc/mfcqt.cpp mfc/NativeDialog.cpp)
set_source_files_properties(${ORIGINAL} app/main.cpp app/DialogBaseNative.cpp PROPERTIES COMPILE_OPTIONS "-include;afxwin.h")
target_compile_definitions(openmpt-native PRIVATE LIBOPENMPT_BUILD MPT_WITH_ZLIB MPT_WITH_MPG123 MPT_WITH_OGG MPT_WITH_VORBIS MPT_WITH_VORBISFILE)
target_include_directories(openmpt-native PRIVATE mfc ${ROOT} ${ROOT}/src ${ROOT}/common ${ROOT}/soundlib ${ROOT}/mptrack)
target_link_libraries(openmpt-native PRIVATE ${ROOT}/bin/libopenmpt.a Qt6::Widgets Qt6::Test PkgConfig::CODECS)

enable_testing()
add_test(NAME dialog COMMAND openmpt-native --selftest ${ROOT}/test/test.xm)
set_tests_properties(dialog PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
