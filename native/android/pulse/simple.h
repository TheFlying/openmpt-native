#pragma once

#include "pulseaudio.h"

struct pa_simple;
pa_simple *pa_simple_new(const char *server, const char *name, pa_stream_direction_t, const char *device, const char *stream, const pa_sample_spec *, const pa_channel_map *, const pa_buffer_attr *, int *error);
void pa_simple_free(pa_simple *);
int pa_simple_write(pa_simple *, const void *data, size_t bytes, int *error);
int pa_simple_drain(pa_simple *, int *error);
int pa_simple_flush(pa_simple *, int *error);
pa_usec_t pa_simple_get_latency(pa_simple *, int *error);
