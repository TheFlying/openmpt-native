# Android has none of the libraries that Linux distributions bring. OpenMPT contains their sources.
set(SOUND ${ROOT}/include)
file(GLOB OGG ${SOUND}/ogg/src/*.c)
file(GLOB VORBIS ${SOUND}/vorbis/lib/*.c)
list(FILTER VORBIS EXCLUDE REGEX "/(barkmel|psytune|tone)\\.c$")
file(GLOB MPG123 ${SOUND}/mpg123/src/compat/*.c ${SOUND}/mpg123/src/libmpg123/*.c)
list(FILTER MPG123 EXCLUDE REGEX "/(calctables|testcpu|dct64_altivec|synth_altivec|getcpuflags_arm)\\.c$")  # As in build/premake/ext-mpg123.lua
add_library(codecs STATIC ${OGG} ${VORBIS} ${MPG123})
set_source_files_properties(${MPG123} PROPERTIES INCLUDE_DIRECTORIES "${SOUND}/mpg123/ports/generic;${SOUND}/mpg123/src/include")
set_source_files_properties(${VORBIS} PROPERTIES INCLUDE_DIRECTORIES ${SOUND}/vorbis/lib)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/ogg/ogg/config_types.h "#include <stdint.h>
typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t ogg_int64_t;
typedef uint64_t ogg_uint64_t;
")
target_include_directories(codecs PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/ogg ${SOUND}/ogg/include ${SOUND}/vorbis/include ${SOUND}/mpg123/src/include)
target_compile_definitions(codecs PUBLIC MPG123_NO_LARGENAME)
target_compile_options(codecs PRIVATE -w -ffast-math)

add_library(sound STATIC android/PulseAAudio.cpp)
target_include_directories(sound PUBLIC android)
target_link_libraries(sound PRIVATE aaudio)

set(LIBRARIES codecs sound z)
set(APP_LIBRARIES log)

add_compile_definitions(MPT_OS_LINUX=1)  # Besides MPT_OS_ANDROID. Includes the thread for the sound output.
