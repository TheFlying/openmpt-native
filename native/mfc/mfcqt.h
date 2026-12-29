// Qt side of the MFC layer. Not visible to the original OpenMPT sources.
#pragma once

#include "DialogTemplate.h"
#include "afxwin.h"

#include <QDialog>
#include <QObject>

class QLineEdit;

// Attached to every native control: remembers its Win32 identity and turns Qt
// events into the window messages that the original code expects.
class ControlHost : public QObject
{
public:
	ControlHost(QWidget *widget, int id, DWORD style);

	static ControlHost *Of(const QWidget *widget);
	static ControlHost *Find(const QWidget *dialog, int id);

	LRESULT Dispatch(UINT message, WPARAM wParam, LPARAM lParam);    // To the attached CWnd, if any
	LRESULT DefaultProc(UINT message, WPARAM wParam, LPARAM lParam);  // What the Windows control does by itself
	void NotifyParent(UINT code);
	void SetText(const QString &text);
	QString Text() const;

	QWidget *const m_widget;
	QLineEdit *const m_edit;
	const int m_id;
	const DWORD m_style;
	CWnd *m_wnd = nullptr;

protected:
	bool eventFilter(QObject *object, QEvent *event) override;
};

class NativeDialog : public QDialog
{
public:
	NativeDialog(const DialogTemplate &tmpl, QWidget *parent);
	void reject() override;

	CWnd *m_wnd = nullptr;
};

void ApplyWindowsLook(bool dark);
