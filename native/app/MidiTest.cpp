// Checks that an imported MIDI file gets its sounds from the SoundFont of the system.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "Moddoc.h"
#include "Mptrack.h"

#include <cstdio>

OPENMPT_NAMESPACE_BEGIN

int MidiTest(CModDoc &modDoc)
{
	const CSoundFile &sndFile = modDoc.GetSoundFile();
	int silent = 0;
	for(INSTRUMENTINDEX i = 1; i <= sndFile.GetNumInstruments(); i++)
	{
		const ModInstrument *instrument = sndFile.Instruments[i];
		bool sound = false;
		for(const SAMPLEINDEX smp : instrument->GetSamples())
			sound |= sndFile.GetSample(smp).HasSampleData();
		silent += !sound;
		std::printf("%s instrument %d: %s\n", sound ? "PASS" : "FAIL", i, instrument->name.buf);
	}
	std::printf("Sounds for the piano: %s\n", CTrackApp::GetMidiLibrary()[0].value_or(P_("none")).ToUTF8().c_str());
	const bool ok = sndFile.GetNumInstruments() > 0 && !silent;
	std::printf("%d instruments, %d without sound\n", sndFile.GetNumInstruments(), silent);
	return ok ? 0 : 1;
}

OPENMPT_NAMESPACE_END
