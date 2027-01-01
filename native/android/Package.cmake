# Everything that goes into the package besides the program
set(PACKAGE ${CMAKE_CURRENT_BINARY_DIR}/package)
set(ANDROID_FILES "" CACHE PATH "Folder with fonts/ and soundfonts/ for the package")
file(COPY android/package/ DESTINATION ${PACKAGE})
file(COPY ${ROOT}/packageTemplate/extraKeymaps DESTINATION ${PACKAGE}/assets/program)
if(ANDROID_FILES)
	file(COPY ${ANDROID_FILES}/ DESTINATION ${PACKAGE}/assets)
endif()
# With Wine, the tracker can use Windows plugins. packaging/android/wine.sh makes these folders.
set(ANDROID_WINE "" CACHE PATH "Folder with a folder for each ABI, which has wine/ and libs/")
if(ANDROID_WINE)
	file(REMOVE_RECURSE ${PACKAGE}/assets/wine ${PACKAGE}/libs)
	file(COPY ${ANDROID_WINE}/${ANDROID_ABI}/wine DESTINATION ${PACKAGE}/assets)
	file(COPY ${ANDROID_WINE}/${ANDROID_ABI}/libs DESTINATION ${PACKAGE})
	execute_process(COMMAND x86_64-w64-mingw32-g++ -O2 -s -static -municode -std=c++20 -w -I. -Isrc -Imptrack/plugins native/bridge/Host.cpp
		-o ${PACKAGE}/assets/wine/PluginHost.exe -lole32 WORKING_DIRECTORY ${ROOT} COMMAND_ERROR_IS_FATAL ANY)
	add_executable(wineloader android/WineLoader.c)
	set_target_properties(wineloader PROPERTIES OUTPUT_NAME libwine SUFFIX .so RUNTIME_OUTPUT_DIRECTORY ${PACKAGE}/libs/${ANDROID_ABI})
	add_dependencies(openmpt-native wineloader)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS bridge/Host.cpp bridge/Protocol.h)
endif()
execute_process(COMMAND ${Python3_EXECUTABLE} packaging/icon.py ${ROOT}/mptrack/res/MPTRACK.ICO ${PACKAGE}/icon.png WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} COMMAND_ERROR_IS_FATAL ANY)
file(MAKE_DIRECTORY ${PACKAGE}/res/mipmap-xxxhdpi)
file(RENAME ${PACKAGE}/icon.png ${PACKAGE}/res/mipmap-xxxhdpi/icon.png)

set_target_properties(openmpt-native PROPERTIES
	QT_ANDROID_PACKAGE_SOURCE_DIR ${PACKAGE}
	QT_ANDROID_PACKAGE_NAME com.github.theflying.openmptnative
	QT_ANDROID_APP_NAME OpenMPT
	QT_ANDROID_COMPILE_SDK_VERSION 36
	QT_ANDROID_MIN_SDK_VERSION 28
	QT_ANDROID_TARGET_SDK_VERSION 34  # From 35 on, Android draws its bars above the program
	QT_ANDROID_VERSION_CODE ${ANDROID_VERSION_CODE}
	QT_ANDROID_VERSION_NAME "${ANDROID_VERSION_NAME}")
qt_finalize_executable(openmpt-native)
