// Shared by the checks that operate the program

#pragma once

#include <QString>

class QWidget;

extern QString g_pictureFolder;

OPENMPT_NAMESPACE_BEGIN

class CModDoc;

int PatternTest(CModDoc &modDoc);
int PlayTest(CModDoc &modDoc);
int PanelTest(CModDoc &modDoc);
int BarTest(CModDoc &modDoc);
int SettingsTest(CModDoc &modDoc);
int MidiTest(CModDoc &modDoc);
int BankTest(CModDoc &modDoc);
int ExportTest(CModDoc &modDoc);
int VstTest(CModDoc &modDoc);

// The numbers are the ones of the physical keys (set 1), as on Windows
void Key(QWidget *widget, int key, quint32 scanCode, Qt::KeyboardModifiers modifiers = Qt::NoModifier, const QString &text = {});
bool ClickTab(const QString &name);

OPENMPT_NAMESPACE_END
