// Resources compiled from mptrack.rc by native/tools/rc2cpp.py.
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
	const int *layout;  // Movement (x, y) and growth (x, y) of the first controls in percent of the growth of the window
	int numLayoutItems;
};

extern const DialogTemplate g_dialogTemplates[];
extern const int g_numDialogTemplates;

const DialogTemplate *FindDialogTemplate(int id);
const DialogTemplate *FindDialogTemplate(const char *name);

struct MenuItemResource { int depth; const char *text; int id; unsigned flags; };
struct MenuResource { int id; const MenuItemResource *items; int numItems; };
struct StringResource { int id; const char *text; };
struct FileResource { int id; const char *type; const unsigned char *data, *end; };

extern const MenuResource g_menuResources[];
extern const int g_numMenuResources;
extern const StringResource g_stringResources[];
extern const int g_numStringResources;
extern const FileResource g_fileResources[];
extern const int g_numFileResources;
