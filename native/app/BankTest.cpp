// Measures how long it takes to play and to import instruments of the loaded sound banks.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "Mainfrm.h"
#include "Moddoc.h"
#include "Mptrack.h"
#include "../soundlib/Dlsbank.h"
#include "openmpt/sounddevice/SoundDevice.hpp"
#include "../soundlib/mod_specifications.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTest>

#include <algorithm>
#include <cstdio>
#include <functional>

OPENMPT_NAMESPACE_BEGIN

int BankTest(CModDoc &modDoc)
{
	(void)QTest::qWaitFor([] { return !CTrackApp::gpDLSBanks.empty(); }, 10000);
	CMainFrame &frame = *CMainFrame::GetMainFrame();
	double worst = 0;
	const auto measure = [&](const char *what, int count, const std::function<void(int)> &function) {
		std::vector<double> times;
		for(int i = 0; i < count; i++)
		{
			QElapsedTimer timer;
			timer.start();
			function(i);
			times.push_back(timer.nsecsElapsed() / 1e6);
			QTest::qWait(40);
		}
		std::sort(times.begin(), times.end());
		worst = std::max(worst, times.back());
		std::printf("  %-34s median %7.1f ms, longest %7.1f ms\n", what, times[times.size() / 2], times.back());
		std::fflush(stdout);
	};
	const auto lock = [](int) { CriticalSection cs; };
	for(const auto &bank : CTrackApp::gpDLSBanks)
	{
		if(!bank || !bank->GetNumInstruments())
			continue;
		const int count = static_cast<int>(bank->GetNumInstruments());
		std::printf("%s, %d instruments\n", bank->GetFileName().GetFilename().ToUTF8().c_str(), count);
		CSoundFile &sndFile = modDoc.GetSoundFile();
		frame.PauseMod();
		measure("Read an instrument", 20, [&](int i) {
			auto song = std::make_unique<CSoundFile>();
			song->Create(MOD_TYPE_MPT, 1);
			song->m_nInstruments = 1;
			bank->ExtractInstrument(*song, 1, i * 7 % count, 0);
		});
		measure("Preview, sound device closed", 10, [&](int i) {
			frame.PauseMod();
			frame.PlayDLSInstrument(*bank, i * 7 % count, 0, NOTE_MIDDLEC);
		});
		measure("Preview, sound device open", 20, [&](int i) { frame.PlayDLSInstrument(*bank, i * 7 % count, 0, NOTE_MIDDLEC); });
		{
			const SoundDevice::IBase *device = frame.gpSoundDevice;
			const auto before = device ? device->GetStreamPosition() : SoundDevice::StreamPosition{};
			QTest::qWait(500);
			std::printf("  Device %s: %.0f ms played in 500 ms, latency %.0f ms\n", device ? mpt::ToCharset(mpt::Charset::UTF8, device->GetDeviceInfo().GetIdentifier()).c_str() : "none",
				device ? (device->GetStreamPosition().Seconds - before.Seconds) * 1000 : 0, device ? device->GetEffectiveBufferAttributes().Latency * 1000 : 0);
		}
		measure("Wait for the sound thread", 20, lock);
		measure("Import into the song", 10, [&](int i) {
			CriticalSection cs;
			if(!sndFile.GetNumInstruments())
				sndFile.m_nInstruments = 1;
			bank->ExtractInstrument(sndFile, 1, i * 7 % count, 0);
			cs.Leave();
			modDoc.UpdateAllViews(nullptr, SampleHint().Info().Names().Data());
			modDoc.UpdateAllViews(nullptr, InstrumentHint().Info().Envelope().Names());
			QCoreApplication::processEvents();
		});
		frame.PauseMod();
	}
	std::printf("Longest: %.1f ms\n", worst);
	return worst < 200 ? 0 : 1;
}

OPENMPT_NAMESPACE_END
