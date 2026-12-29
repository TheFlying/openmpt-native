// Stand-in for mptrack/DialogBase.cpp, which needs the main window and the
// keyboard shortcut handler. Goes away once those have been ported.

#include "stdafx.h"
#include "DialogBase.h"

OPENMPT_NAMESPACE_BEGIN

BEGIN_MESSAGE_MAP(DialogBase, CDialog)
END_MESSAGE_MAP()

BOOL DialogBase::OnInitDialog()
{
	UpdateDPI();
	EnableToolTips();
	return CDialog::OnInitDialog();
}

BOOL DialogBase::PreTranslateMessage(MSG *msg) { return CDialog::PreTranslateMessage(msg); }
INT_PTR DialogBase::OnToolHitTest(CPoint point, TOOLINFO *ti) const { return CDialog::OnToolHitTest(point, ti); }
void DialogBase::UpdateDPI() { m_dpi = 96; }  // Qt scales for us

OPENMPT_NAMESPACE_END
