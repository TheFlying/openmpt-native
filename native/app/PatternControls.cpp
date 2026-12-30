// Stands in for the panel above the pattern editor (mptrack/Ctrl_pat.cpp) until that
// is ported: an invisible window that keeps the state the pattern editor asks for,
// with the same rules as the original.

#include "stdafx.h"

#include "mfcqt.h"

#include "Mainfrm.h"
#include "Moddoc.h"
#include "Mptrack.h"
#include "TrackerSettings.h"
#include "View_pat.h"
#include "WindowMessages.h"

OPENMPT_NAMESPACE_BEGIN

class PatternControls : public CWnd
{
public:
	PatternControls(CView &view) : m_view{view} {}

protected:
	CView &m_view;
	ORDERINDEX m_order = 0;
	INSTRUMENTINDEX m_instrument = 0;
	bool m_record = TrackerSettings::Instance().gbPatternRecord;
	bool m_follow = !(TrackerSettings::Instance().patternSetup & PatternSetup::FollowSongOffByDefault);

	CSoundFile *SoundFile() const
	{
		auto modDoc = static_cast<CModDoc *>(m_view.GetDocument());
		return modDoc ? &modDoc->GetSoundFile() : nullptr;
	}
	LRESULT Send(UINT message, LPARAM param) { return m_view.SendMessage(WM_MOD_VIEWMSG, message, param); }

	void StepInstrument(CSoundFile &sndFile, int step)
	{
		const int count = (sndFile.GetNumInstruments() ? sndFile.GetNumInstruments() : sndFile.GetNumSamples()) + 1;
		m_instrument = static_cast<INSTRUMENTINDEX>((m_instrument + step + count) % count);
	}

	void PostNcDestroy() override { delete this; }

	LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam) override
	{
		if(message != WM_MOD_CTRLMSG)
			return CWnd::WindowProc(message, wParam, lParam);
		CSoundFile *sndFile = SoundFile();
		if(!sndFile)
			return 0;
		const auto &order = sndFile->Order();
		auto &settings = TrackerSettings::Instance();
		switch(wParam)
		{
		case CTRLMSG_SETVIEWWND:
			Send(VIEWMSG_SETCTRLWND, reinterpret_cast<LPARAM>(m_hWnd));
			Send(VIEWMSG_FOLLOWSONG, m_follow);
			Send(VIEWMSG_SETSPACING, settings.gnPatternSpacing);
			Send(VIEWMSG_SETRECORD, m_record);
			Send(VIEWMSG_SETVUMETERS, settings.gbPatternVUMeters);
			Send(VIEWMSG_SETPLUGINNAMES, settings.gbPatternPluginNames);
			return 0;
		case CTRLMSG_GETCURRENTPATTERN: return order.IsValidPat(m_order) ? order[m_order] : 0;
		case CTRLMSG_GETCURRENTORDER: return m_order;
		case CTRLMSG_NOTIFYCURRENTORDER:
		case CTRLMSG_SETCURRENTORDER:
			if(static_cast<size_t>(lParam) < order.size())
				m_order = static_cast<ORDERINDEX>(lParam);
			return 0;
		case CTRLMSG_PREVORDER:
		case CTRLMSG_NEXTORDER:
			m_order = (wParam == CTRLMSG_PREVORDER) ? order.GetPreviousOrderIgnoringSkips(m_order) : order.GetNextOrderIgnoringSkips(m_order);
			if(order.IsValidPat(m_order))
				Send(VIEWMSG_SETCURRENTPATTERN, order[m_order]);
			return 0;
		case CTRLMSG_GETCURRENTINSTRUMENT: return m_instrument;
		case CTRLMSG_SETCURRENTINSTRUMENT:
		case CTRLMSG_PAT_SETINSTRUMENT:
			if(lParam < 0 || lParam > (sndFile->GetNumInstruments() ? sndFile->GetNumInstruments() : sndFile->GetNumSamples()))
				return FALSE;
			m_instrument = static_cast<INSTRUMENTINDEX>(lParam);
			return TRUE;
		case CTRLMSG_PAT_PREVINSTRUMENT: StepInstrument(*sndFile, -1); return 0;
		case CTRLMSG_PAT_NEXTINSTRUMENT: StepInstrument(*sndFile, 1); return 0;
		case CTRLMSG_SETSPACING:
			settings.gnPatternSpacing = std::min(static_cast<UINT>(lParam), static_cast<UINT>(MAX_SPACING));
			Send(VIEWMSG_SETSPACING, settings.gnPatternSpacing);
			return 0;
		case CTRLMSG_SETRECORD:
			m_record = (lParam >= 0) ? (lParam != 0) : !m_record;
			settings.gbPatternRecord = m_record;
			Send(VIEWMSG_SETRECORD, m_record);
			return 0;
		case CTRLMSG_PAT_FOLLOWSONG:
			m_follow = (lParam == 1) ? !m_follow : false;
			Send(VIEWMSG_FOLLOWSONG, m_follow);
			return 0;
		case CTRLMSG_PAT_LOOP:
			sndFile->m_PlayState.m_flags.set(SONG_PATTERNLOOP, (lParam == -1) ? !sndFile->m_PlayState.m_flags[SONG_PATTERNLOOP] : (lParam != 0));
			return 0;
		case CTRLMSG_TOGGLE_OVERFLOW_PASTE:
			settings.patternSetup ^= PatternSetup::OverflowPaste;
			return 0;
		case CTRLMSG_TOGGLE_METRONOME:
			settings.metronomeEnabled = !settings.metronomeEnabled;
			CMainFrame::GetMainFrame()->UpdateMetronomeSamples();
			return 0;
		case CTRLMSG_PAT_NEWPATTERN:
		case CTRLMSG_PAT_DUPPATTERN:
		case CTRLMSG_PAT_SETSEQUENCE:
		case CTRLMSG_PAT_SETORDERLISTFOCUS:
			throw NotPorted{"order list"};
		}
		return 0;  // Only changes what the panel shows
	}
};


void AttachPatternControls(CView &view, CWnd &frame)
{
	auto controls = new PatternControls{view};
	if(controls->Create(_T("PatternControls"), _T(""), WS_CHILD, CRect{0, 0, 0, 0}, &frame, 0))
		controls->PostMessage(WM_MOD_CTRLMSG, CTRLMSG_SETVIEWWND);  // After the song has been loaded
}

OPENMPT_NAMESPACE_END
