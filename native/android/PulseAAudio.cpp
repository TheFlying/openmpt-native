// Sound output for Android behind the few functions of PulseAudio that the original SoundDevicePulseSimple.cpp calls

#include <pulse/simple.h>

#include <aaudio/AAudio.h>

#include <algorithm>
#include <ctime>

struct pa_simple
{
	AAudioStream *stream = nullptr;
	pa_sample_spec spec;
	pa_buffer_attr attributes;
	bool started = false;
};

const char *pa_strerror(int error) { return AAudio_convertResultToText(error); }

static int Fail(aaudio_result_t result, int *error)
{
	if(error)
		*error = result;
	return -1;
}

// Headphones were plugged in or out: Android ends the stream, the program continues on the new device
static aaudio_result_t Open(pa_simple &s)
{
	AAudioStreamBuilder *builder = nullptr;
	aaudio_result_t result = AAudio_createStreamBuilder(&builder);
	if(result != AAUDIO_OK)
		return result;
	const int32_t frameSize = s.spec.channels * static_cast<int32_t>(sizeof(float));
	AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
	AAudioStreamBuilder_setSampleRate(builder, static_cast<int32_t>(s.spec.rate));
	AAudioStreamBuilder_setChannelCount(builder, s.spec.channels);
	AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_MEDIA);
	AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_MUSIC);
	AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
	if(s.attributes.maxlength)
		AAudioStreamBuilder_setBufferCapacityInFrames(builder, static_cast<int32_t>(s.attributes.maxlength) / frameSize);
	result = AAudioStreamBuilder_openStream(builder, &s.stream);
	AAudioStreamBuilder_delete(builder);
	s.started = false;
	if(result == AAUDIO_OK && s.attributes.maxlength)
		AAudioStream_setBufferSizeInFrames(s.stream, static_cast<int32_t>(s.attributes.maxlength) / frameSize);
	return result;
}

pa_simple *pa_simple_new(const char *, const char *, pa_stream_direction_t, const char *, const char *, const pa_sample_spec *spec, const pa_channel_map *, const pa_buffer_attr *attributes, int *error)
{
	auto s = new pa_simple{};
	s->spec = *spec;
	if(attributes)
		s->attributes = *attributes;
	if(const aaudio_result_t result = Open(*s); result != AAUDIO_OK)
	{
		Fail(result, error);
		delete s;
		return nullptr;
	}
	return s;
}

void pa_simple_free(pa_simple *s)
{
	if(s->stream)
		AAudioStream_close(s->stream);
	delete s;
}

int pa_simple_write(pa_simple *s, const void *data, size_t bytes, int *error)
{
	auto samples = static_cast<const float *>(data);
	auto frames = static_cast<int32_t>(bytes / (s->spec.channels * sizeof(float)));
	for(int lost = 0; frames > 0;)
	{
		aaudio_result_t result = AAUDIO_ERROR_DISCONNECTED;
		if(s->stream)
			result = AAudioStream_write(s->stream, samples, frames, s->started ? 1000000000 : 0);
		if(result == AAUDIO_ERROR_DISCONNECTED && lost++ < 3)
		{
			if(s->stream)
				AAudioStream_close(s->stream);
			s->stream = nullptr;
			if(Open(*s) != AAUDIO_OK)
				s->stream = nullptr;
			continue;
		}
		if(result < 0 || (result == 0 && s->started))
			return Fail(result < 0 ? result : AAUDIO_ERROR_TIMEOUT, error);
		samples += static_cast<size_t>(result) * s->spec.channels;
		frames -= result;
		// Starts once the buffer is full
		if(!s->started && frames > 0)
		{
			if(result = AAudioStream_requestStart(s->stream); result != AAUDIO_OK)
				return Fail(result, error);
			s->started = true;
		}
	}
	return 0;
}

int pa_simple_drain(pa_simple *s, int *error)
{
	if(!s->stream)
		return 0;
	if(!s->started)
		AAudioStream_requestStart(s->stream);
	const aaudio_result_t result = AAudioStream_requestStop(s->stream);  // Plays what was written
	s->started = false;
	aaudio_stream_state_t state = AAUDIO_STREAM_STATE_STOPPING;
	if(result == AAUDIO_OK)
		AAudioStream_waitForStateChange(s->stream, AAUDIO_STREAM_STATE_STOPPING, &state, 500000000);
	return result == AAUDIO_OK || result == AAUDIO_ERROR_DISCONNECTED ? 0 : Fail(result, error);
}

int pa_simple_flush(pa_simple *s, int *error) { return pa_simple_drain(s, error); }

pa_usec_t pa_simple_get_latency(pa_simple *s, int *)
{
	if(!s->stream || !s->started)
		return 0;
	const int64_t written = AAudioStream_getFramesWritten(s->stream);
	int64_t frame = 0, time = 0;
	if(AAudioStream_getTimestamp(s->stream, CLOCK_MONOTONIC, &frame, &time) == AAUDIO_OK)
	{
		timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		frame += (now.tv_sec * 1000000000ll + now.tv_nsec - time) * s->spec.rate / 1000000000;
	} else
		frame = AAudioStream_getFramesRead(s->stream);
	return static_cast<pa_usec_t>(std::max<int64_t>(written - frame, 0)) * 1000000 / s->spec.rate;
}
