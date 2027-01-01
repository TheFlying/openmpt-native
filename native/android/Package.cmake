# Everything that goes into the package besides the program
set(PACKAGE ${CMAKE_CURRENT_BINARY_DIR}/package)
set(ANDROID_FILES "" CACHE PATH "Folder with fonts/ and soundfonts/ for the package")
file(COPY android/package/ DESTINATION ${PACKAGE})
file(COPY ${ROOT}/packageTemplate/extraKeymaps DESTINATION ${PACKAGE}/assets/program)
if(ANDROID_FILES)
	file(COPY ${ANDROID_FILES}/ DESTINATION ${PACKAGE}/assets)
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
