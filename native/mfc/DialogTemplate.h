// Dialog layouts compiled from mptrack.rc by native/tools/rc2cpp.py.
#pragma once

#include <cstdint>

struct DialogControl
{
	const char *windowClass;
	const char *text;
	int id;
	uint32_t style;
	int x, y, w, h;  // Dialog units
};

struct DialogTemplate
{
	const char *name;
	int id;
	const char *caption;
	uint32_t style;
	int w, h;  // Dialog units
	int fontSize;
	const char *fontName;
	const DialogControl *controls;
	int numControls;
};

extern const DialogTemplate g_dialogTemplates[];
extern const int g_numDialogTemplates;

const DialogTemplate *FindDialogTemplate(int id);
const DialogTemplate *FindDialogTemplate(const char *name);
