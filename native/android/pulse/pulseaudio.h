// The part of PulseAudio's interface that the original sound output uses, implemented with Android's AAudio (PulseAAudio.cpp)
#pragma once

#include <cstddef>
#include <cstdint>

typedef uint64_t pa_usec_t;
enum pa_sample_format_t { PA_SAMPLE_FLOAT32 };
enum pa_stream_direction_t { PA_STREAM_PLAYBACK };
struct pa_sample_spec { pa_sample_format_t format; uint32_t rate; uint8_t channels; };
struct pa_buffer_attr { uint32_t maxlength, tlength, prebuf, minreq, fragsize; };
struct pa_channel_map;
const char *pa_strerror(int error);
inline const char *pa_get_library_version() { return "17.0.0"; }
