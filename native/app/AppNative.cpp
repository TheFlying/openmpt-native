// Linux versions of small parts of the tracker whose originals only make sense
// on Windows or are not ported yet but must not disturb the start of the program.

#include "stdafx.h"

#include "mfcqt.h"

#include "AboutDialog.h"
#include "AutoSaver.h"
#include "ChannelManagerDlg.h"
#include "dlg_misc.h"
#include "ExceptionHandler.h"
#include "FileDialog.h"
#include "IPCWindow.h"
#include "LinkResolver.h"
#include "MidiDeviceManager.h"
#include "MPTrackWine.h"
#include "Mptrack.h"
#include "ResizableDialog.h"
#include "TuningDialog.h"
#include "UpdateCheck.h"
#include "WineSoundDeviceStub.h"
#include "../soundlib/mod_specifications.h"

#include <QFileDialog>
#include <QFileInfo>

OPENMPT_NAMESPACE_BEGIN

const mpt::Charset TuningCharsetFallback = mpt::Charset::Locale;

// Crashes are left to the system (core dumps)
bool ExceptionHandler::fullMemDump = false;
bool ExceptionHandler::stopSoundDeviceOnCrash = false;
bool ExceptionHandler::stopSoundDeviceBeforeDump = false;
bool ExceptionHandler::delegateToWindowsHandler = false;
bool ExceptionHandler::debugExceptionHandler = false;
bool ExceptionHandler::useAnyCrashHandler = false;
bool ExceptionHandler::useImplicitFallbackSEH = false;
bool ExceptionHandler::useExplicitSEH = false;
bool ExceptionHandler::handleStdTerminate = false;
bool ExceptionHandler::handleStdUnexpected = false;
bool ExceptionHandler::handleMfcExceptions = false;
void ExceptionHandler::Register() {}
void ExceptionHandler::ConfigureSystemHandler() {}
void ExceptionHandler::UnconfigureSystemHandler() {}
void ExceptionHandler::Unregister() {}
void ExceptionHandler::TaintProcess(TaintReason) {}
ExceptionHandler::Context *ExceptionHandler::SetContext(Context *context) noexcept
{
	static thread_local Context *current = nullptr;
	return std::exchange(current, context);
}
void ExceptionHandler::UnhandledMFCException(CException *e, const MSG *) { e->Delete(); }
void DebugTraceDump() {}
void AssertHandler(const mpt::source_location &loc, const char *expr, const char *msg)
{
	std::fprintf(stderr, "%s:%d: Assertion failed: %s %s\n", loc.file_name(), static_cast<int>(loc.line()), expr, msg ? msg : "");
}

// Links are resolved by the system, but the type of a file depends on the name of the original
LinkResolver::LinkResolver() {}
LinkResolver::~LinkResolver() {}
mpt::PathString LinkResolver::Resolve(const TCHAR *path)
{
	const QFileInfo info{QString::fromWCharArray(path)};
	return info.isSymLink() && info.isFile() ? mpt::PathString::FromWide(info.canonicalFilePath().toStdWString()) : mpt::PathString{};
}

// Not ported yet: finding other running instances
void IPCWindow::Open(HINSTANCE) {}
void IPCWindow::Close() {}
void IPCWindow::UpdateLastUsed() {}
bool IPCWindow::SendToIPC(const std::vector<mpt::PathString> &, bool) { return false; }

// Not ported yet
CAutoSaver::CAutoSaver() {}
bool CAutoSaver::IsEnabled() const { return false; }
bool CAutoSaver::DoSave() { return true; }

CAboutDlg *CAboutDlg::instance = nullptr;
CChannelManagerDlg *CChannelManagerDlg::sharedInstance_ = nullptr;
void MsgBoxHidable(enMsgBoxHidableMessage) {}

// Not needed on Linux
void WineIntegration::Initialize() {}
void WineIntegration::Load() {}

// Not ported yet: sound output and MIDI. There are no devices for now.
std::vector<SoundDevice::Info> SoundDevice::SoundDeviceStub::EnumerateDevices(ILogger &, SoundDevice::SysInfo) { return {}; }
struct MidiDeviceManager::SharedInputPort {};
struct MidiDeviceManager::SharedOutputPort {};
MidiDeviceManager::~MidiDeviceManager() {}
MidiDeviceManager &MidiDeviceManager::Instance()
{
	static MidiDeviceManager instance;
	return instance;
}
std::vector<MidiPortInfo> MidiDeviceManager::EnumerateInputPorts() { return {}; }
void MidiDeviceManager::UpdateSyncPoint(int64, uint64, double, uint32) {}
std::unique_ptr<MidiInputHandle> MidiDeviceManager::OpenInput(MidiPortID, IMidiInputCallback *) { return nullptr; }
MidiInputHandle::~MidiInputHandle() {}

// Updates of the Windows version are of no use here
bool CUpdateCheck::IsSuitableUpdateMoment() { return false; }
void CUpdateCheck::WaitForUpdateCheckFinished() {}
mpt::ustring CUpdateCheck::GetDefaultAPIURL() { return {}; }
std::vector<mpt::ustring> CUpdateCheck::GetDefaultUpdateSigningKeysRootAnchors() { return {}; }

// Not ported yet: moving the controls when the size changes. The dialogs keep their original size.
BEGIN_MESSAGE_MAP(ResizableDialog, DialogBase)
END_MESSAGE_MAP()
ResizableDialog::ResizableDialog(UINT id, CWnd *parent)
	: DialogBase{id, parent}
{
}
BOOL ResizableDialog::OnInitDialog() { return DialogBase::OnInitDialog(); }
void ResizableDialog::PostNcDestroy() { DialogBase::PostNcDestroy(); }
void ResizableDialog::ResizeDynamicLayout() {}

void AppendNotesToControl(CComboBox &combobox, ModCommand::NOTE noteStart, ModCommand::NOTE noteEnd)
{
	for(ModCommand::NOTE note = noteStart; note <= std::min(ModCommand::NOTE(NOTE_MAX), noteEnd); note++)
		combobox.SetItemData(combobox.AddString(mpt::ToCString(CSoundFile::GetNoteName(note, CSoundFile::GetDefaultNoteNames()))), note);
}
void AppendNotesToControlEx(CComboBox &combobox, const CSoundFile &sndFile, INSTRUMENTINDEX instr, ModCommand::NOTE noteStart, ModCommand::NOTE noteEnd)
{
	const CModSpecifications &specs = sndFile.GetModSpecifications();
	const bool addSpecial = noteStart == noteEnd;
	for(ModCommand::NOTE note = addSpecial ? specs.noteMin : noteStart; note <= (addSpecial ? specs.noteMax : noteEnd); note++)
		combobox.SetItemData(combobox.AddString(mpt::ToCString(sndFile.GetNoteName(note, instr))), note);
	for(int note = NOTE_MIN_SPECIAL; addSpecial && note <= NOTE_MAX_SPECIAL; note++)
	{
		if(specs.HasNote(static_cast<ModCommand::NOTE>(note)))
			combobox.SetItemData(combobox.AddString(szSpecialNoteNamesMPT[note - NOTE_MIN_SPECIAL]), static_cast<DWORD_PTR>(note));
	}
}

////////////////////////////////////////////////////////////////////////////////
// File dialogs of the desktop

static QString ToQ(const mpt::RawPathString &path) { return QFile::decodeName(QByteArray{path.data(), static_cast<qsizetype>(path.size())}); }
static mpt::RawPathString FromQ(const QString &path) { return mpt::RawPathString{QFile::encodeName(path).constData()}; }
static QWidget *ParentWidget(CWnd *parent)
{
	if(!parent)
		parent = AfxGetMainWnd();
	return parent && IsWindow(parent->m_hWnd) ? ToWidget(parent->m_hWnd)->window() : nullptr;
}

bool FileDialog::Show(CWnd *parent)
{
	m_filenames.clear();
	const QString caption = m_caption.IsEmpty() ? (m_load ? "Open" : "Save As") : QString::fromWCharArray(m_caption);
	QFileDialog dialog{ParentWidget(parent), caption, ToQ(m_workingDirectory)};
	dialog.setAcceptMode(m_load ? QFileDialog::AcceptOpen : QFileDialog::AcceptSave);
	dialog.setFileMode(!m_load ? QFileDialog::AnyFile : m_multiSelect ? QFileDialog::ExistingFiles : QFileDialog::ExistingFile);

	// "description|*.a;*.b|description|*.c||". Linux distinguishes upper and lower case, but modules from other systems use both.
	const QStringList parts = ToQ(m_extFilter).split('|');
	QStringList filters;
	for(qsizetype i = 0; i + 1 < parts.size() && !parts[i].isEmpty(); i += 2)
	{
		QStringList patterns;
		for(const QString &pattern : parts[i + 1].split(';', Qt::SkipEmptyParts))
		{
			QString any;
			for(const QChar c : pattern.trimmed())
				any += c.isLetter() ? QString{"[%1%2]"}.arg(c.toLower()).arg(c.toUpper()) : QString{c};
			patterns << (pattern.trimmed() == "*.*" ? QString{"*"} : any);
		}
		filters << QString{parts[i]}.replace('(', '[').replace(')', ']') + " (" + patterns.join(' ') + ")";
	}
	if(!filters.isEmpty())
	{
		dialog.setNameFilters(filters);
		if(m_filterIndex)
			dialog.selectNameFilter(filters.value(*m_filterIndex - 1, filters.front()));
	}
	if(!m_defaultFilename.empty())
		dialog.selectFile(ToQ(m_defaultFilename));
	if(!m_load)
		dialog.setDefaultSuffix(ToQ(m_defaultExtension));
	if(dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
		return false;

	for(const QString &file : dialog.selectedFiles())
		m_filenames.push_back(mpt::PathString::FromNative(FromQ(file)));
	const QFileInfo first{dialog.selectedFiles().front()};
	if(m_filterIndex && !filters.isEmpty())
		*m_filterIndex = static_cast<int>(filters.indexOf(dialog.selectedNameFilter())) + 1;
	m_workingDirectory = FromQ(first.absolutePath() + "/");
	m_extension = FromQ(first.suffix());
	return true;
}

bool BrowseForFolder::Show(CWnd *parent)
{
	const QString path = QFileDialog::getExistingDirectory(ParentWidget(parent), QString::fromWCharArray(m_caption), ToQ(m_workingDirectory.AsNative()));
	if(path.isEmpty())
		return false;
	m_workingDirectory = mpt::PathString::FromNative(FromQ(path + "/"));
	return true;
}

OPENMPT_NAMESPACE_END
