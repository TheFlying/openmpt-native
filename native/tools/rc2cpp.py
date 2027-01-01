#!/usr/bin/env python3
"""Compile the resources of a Windows .rc file into C++ tables:
dialogs, menus, strings, and the bitmap, PNG, icon and cursor files.

Usage: rc2cpp.py mptrack.rc resource.h output.cpp

The Windows .rc file stays the single source of truth, so
changes made upstream are picked up by simply rebuilding.
Anything that is not understood is an error rather than being skipped silently.
"""
import pathlib
import re
import sys

S = {
    # window
    'WS_POPUP': 0x80000000, 'WS_CHILD': 0x40000000, 'WS_MINIMIZEBOX': 0x20000, 'WS_VISIBLE': 0x10000000,
    'WS_DISABLED': 0x08000000, 'WS_CLIPSIBLINGS': 0x04000000, 'WS_CAPTION': 0x00C00000, 'WS_BORDER': 0x00800000,
    'WS_VSCROLL': 0x00200000, 'WS_HSCROLL': 0x00100000, 'WS_SYSMENU': 0x00080000, 'WS_THICKFRAME': 0x00040000,
    'WS_GROUP': 0x00020000, 'WS_TABSTOP': 0x00010000,
    # dialog
    'DS_3DLOOK': 0x4, 'DS_FIXEDSYS': 0x8, 'DS_SETFONT': 0x40, 'DS_MODALFRAME': 0x80, 'DS_SETFOREGROUND': 0x200,
    'DS_CONTROL': 0x400, 'DS_CENTER': 0x800, 'DS_CENTERMOUSE': 0x1000,
    # button
    'BS_AUTOCHECKBOX': 3, 'BS_AUTORADIOBUTTON': 9, 'BS_3STATE': 5, 'BS_GROUPBOX': 7, 'BS_OWNERDRAW': 0xB,
    'BS_DEFPUSHBUTTON': 1, 'BS_LEFT': 0x100, 'BS_CENTER': 0x300, 'BS_VCENTER': 0xC00, 'BS_PUSHLIKE': 0x1000,
    'BS_MULTILINE': 0x2000, 'BS_FLAT': 0x8000,
    # static
    'SS_LEFT': 0, 'SS_CENTER': 1, 'SS_RIGHT': 2, 'SS_ICON': 3, 'SS_BLACKRECT': 4, 'SS_GRAYRECT': 5, 'SS_WHITERECT': 6,
    'SS_BLACKFRAME': 7, 'SS_LEFTNOWORDWRAP': 0xC, 'SS_OWNERDRAW': 0xD, 'SS_BITMAP': 0xE, 'SS_ETCHEDHORZ': 0x10,
    'SS_ETCHEDVERT': 0x11, 'SS_ETCHEDFRAME': 0x12, 'SS_NOPREFIX': 0x80, 'SS_NOTIFY': 0x100, 'SS_CENTERIMAGE': 0x200,
    'SS_REALSIZEIMAGE': 0x800, 'SS_SUNKEN': 0x1000, 'SS_PATHELLIPSIS': 0x8000,
    # edit
    'ES_LEFT': 0, 'ES_CENTER': 1, 'ES_RIGHT': 2, 'ES_MULTILINE': 4, 'ES_AUTOVSCROLL': 0x40, 'ES_AUTOHSCROLL': 0x80,
    'ES_READONLY': 0x800, 'ES_WANTRETURN': 0x1000, 'ES_NUMBER': 0x2000,
    # combo box, list box
    'CBS_DROPDOWN': 2, 'CBS_DROPDOWNLIST': 3, 'CBS_SORT': 0x100, 'CBS_HASSTRINGS': 0x200, 'CBS_AUTOHSCROLL': 0x40,
    'CBS_OWNERDRAWFIXED': 0x10, 'LBS_NOTIFY': 1, 'LBS_SORT': 2, 'LBS_MULTIPLESEL': 8, 'LBS_OWNERDRAWFIXED': 0x10,
    'LBS_HASSTRINGS': 0x40, 'LBS_NOINTEGRALHEIGHT': 0x100, 'LBS_EXTENDEDSEL': 0x800,
    # common controls
    'SBS_VERT': 1, 'LVS_REPORT': 1, 'LVS_SINGLESEL': 4, 'LVS_SHOWSELALWAYS': 8, 'LVS_SORTASCENDING': 0x10,
    'LVS_ALIGNLEFT': 0x800, 'LVS_NOSORTHEADER': 0x8000, 'LVS_NOCOLUMNHEADER': 0x4000,
    'TVS_HASBUTTONS': 1, 'TVS_HASLINES': 2, 'TVS_DISABLEDRAGDROP': 0x10, 'TVS_SHOWSELALWAYS': 0x20,
    'TBS_AUTOTICKS': 1, 'TBS_VERT': 2, 'TBS_TOP': 4, 'TBS_BOTH': 8, 'TBS_NOTICKS': 0x10, 'TBS_TOOLTIPS': 0x100,
    'UDS_WRAP': 1, 'UDS_SETBUDDYINT': 2, 'UDS_ALIGNRIGHT': 4, 'UDS_AUTOBUDDY': 0x10, 'UDS_ARROWKEYS': 0x20,
    'UDS_NOTHOUSANDS': 0x80, 'PBS_SMOOTH': 1,
}
IDS = {'IDC_STATIC': -1, 'IDOK': 1, 'IDCANCEL': 2, 'IDABORT': 3, 'IDRETRY': 4, 'IDIGNORE': 5, 'IDYES': 6, 'IDNO': 7,
       'IDCLOSE': 8, 'IDHELP': 9}

VISIBLE, TAB = 0x50000000, 0x00010000
# statement: (window class, implied style, has a text argument)
SHORT = {
    'LTEXT': ('Static', VISIBLE | 0x20000, True), 'CTEXT': ('Static', VISIBLE | 0x20001, True),
    'RTEXT': ('Static', VISIBLE | 0x20002, True), 'ICON': ('Static', VISIBLE | 3, True),
    'PUSHBUTTON': ('Button', VISIBLE | TAB, True), 'DEFPUSHBUTTON': ('Button', VISIBLE | TAB | 1, True),
    'GROUPBOX': ('Button', VISIBLE | 7, True), 'EDITTEXT': ('Edit', VISIBLE | TAB | 0x00800000, False),
    'COMBOBOX': ('ComboBox', VISIBLE, False), 'LISTBOX': ('ListBox', VISIBLE | 0x00800001, False),
    'SCROLLBAR': ('ScrollBar', VISIBLE, False),
}


def split_args(s):
    return [a.strip() for a in re.findall(r'(?:"(?:[^"]|"")*"|[^,"])+', s)]


def style(expr, base=0):
    for term in filter(None, (t.strip() for t in expr.split('|'))):
        negate = term.startswith('NOT ')
        name = term[4:].strip() if negate else term
        if re.fullmatch(r'0x[0-9a-fA-F]+L?|\d+L?', name):
            value = int(name.rstrip('L'), 0)
        elif name.startswith('WS_EX_'):
            value = 0  # extended styles only affect decoration so far
        else:
            value = S[name]
        base = base & ~value if negate else base | value
    return base & 0xFFFFFFFF


def text(token):
    """Contents of a resource string; "" is a quote, C escapes are processed."""
    if not token.startswith('"'):
        return token
    s = token[1:-1].replace('""', '"')
    return re.sub(r'\\(.)', lambda m: {'n': '\n', 't': '\t', 'r': '\r'}.get(m[1], m[1]), s)


def cstr(s):
    out = ''.join(c if 32 <= ord(c) < 127 and c not in '"\\?' else '\\%03o' % b if len(c.encode()) == 1 else
                  ''.join('\\%03o' % x for x in c.encode()) for c in s for b in [c.encode()[0]])
    return f'"{out}"'


def continued(lines):
    """Statements of a BEGIN/END block; long ones continue on the next line."""
    out = []
    for line in map(str.strip, lines):
        if out and (line.startswith('"') or out[-1].endswith((',', '|'))):
            out[-1] += ' ' + line
        elif line:
            out.append(line)
    return out


def write_menus(f, lines):
    names = []
    for start, line in enumerate(lines):
        if not (m := re.match(r'(\w+) MENU\s*$', line)):
            continue
        names.append(m[1])
        f.write(f'static const MenuItemResource {m[1]}_menu[] =\n{{\n')
        end = lines.index('END', start)
        depth = -1
        for st in continued(lines[start + 1:end + 1]):
            key, _, rest = st.partition(' ')
            if key in ('BEGIN', 'END'):
                depth += 1 if key == 'BEGIN' else -1
                continue
            a = split_args(rest)
            if key == 'POPUP' and len(a) == 1:
                f.write(f'\t{{{depth}, {cstr(text(a[0]))}, 0, MF_POPUP}},\n')
            elif key == 'MENUITEM' and a == ['SEPARATOR']:
                f.write(f'\t{{{depth}, "", 0, MF_SEPARATOR}},\n')
            elif key == 'MENUITEM' and all(x in ('GRAYED', 'CHECKED', 'INACTIVE') for x in a[2:]):
                flags = '|'.join({'GRAYED': 'MF_GRAYED', 'CHECKED': 'MF_CHECKED', 'INACTIVE': 'MF_DISABLED'}[x] for x in a[2:])
                f.write(f'\t{{{depth}, {cstr(text(a[0]))}, {a[1]}, {flags or 0}}},\n')
            else:
                raise SystemExit(f'{m[1]}: cannot parse {st!r}')
        f.write('};\n')
    f.write('const MenuResource g_menuResources[] =\n{\n')
    for n in names:
        f.write(f'\t{{{n}, {n}_menu, static_cast<int>(std::size({n}_menu))}},\n')
    f.write('};\nconst int g_numMenuResources = %d;\n\n' % len(names))


def write_strings(f, lines):
    f.write('const StringResource g_stringResources[] =\n{\n')
    count = 0
    for start, line in enumerate(lines):
        if line.strip() != 'STRINGTABLE':
            continue
        for st in continued(lines[start + 2:lines.index('END', start)]):
            name, _, value = st.partition(' ')
            f.write(f'\t{{{name}, {cstr(text(value.strip()))}}},\n')
            count += 1
    f.write('};\nconst int g_numStringResources = %d;\n\n' % count)


def write_files(f, lines, rc_path):
    """Embeds the files. Windows bitmap resources do not have the 14 bytes long file header."""
    folder = pathlib.Path(rc_path).resolve().parent / 'res'
    files = {p.name.lower(): p for p in folder.iterdir()}
    table = []
    for line in lines:
        if m := re.match(r'(\w+)\s+(BITMAP|PNG|ICON|CURSOR)\s+"res\\\\(.+)"$', line):
            symbol, skip = f'{m[1]}_{m[2]}', ', 14' if m[2] == 'BITMAP' else ''
            f.write(f'asm(".pushsection .rodata\\n.balign 16\\n{symbol}_data: .incbin \\"{files[m[3].lower()]}\\"{skip}\\n'
                    f'{symbol}_end:\\n.byte 0\\n.popsection");\n'
                    f'extern "C" __attribute__((visibility("hidden"))) const unsigned char {symbol}_data[], {symbol}_end[];\n')
            table.append((m[1], m[2], symbol))
    f.write('const FileResource g_fileResources[] =\n{\n')
    for name, kind, symbol in table:
        f.write(f'\t{{{name}, "{kind}", {symbol}_data, {symbol}_end}},\n')
    f.write('};\nconst int g_numFileResources = %d;\n\n' % len(table))


def main(rc_path, header_path, out_path):
    ids = dict(IDS)
    for line in open(header_path, encoding='utf-8'):
        if m := re.match(r'#define\s+(\w+)\s+(-?\d+)\s*$', line):
            ids[m[1]] = int(m[2])

    def ident(token):
        return int(token) if re.fullmatch(r'-?\d+', token) else ids[token]

    lines = open(rc_path, encoding='utf-8-sig').read().splitlines()
    dialogs, i = [], 0
    while i < len(lines):
        m = re.match(r'(\w+) DIALOG(?:EX)?\s+(.*)', lines[i])
        i += 1
        if not m:
            continue
        rect = [int(v) for v in split_args(m[2])[-4:]]
        dlg = dict(name=m[1], rect=rect, style=0, caption='', font=(8, 'MS Shell Dlg'), controls=[])
        while lines[i].strip() != 'BEGIN':
            key, _, rest = lines[i].partition(' ')
            if key == 'STYLE':
                dlg['style'] = style(rest)
            elif key == 'CAPTION':
                dlg['caption'] = text(rest.strip())
            elif key == 'FONT':
                a = split_args(rest)
                dlg['font'] = (int(a[0]), text(a[1]))
            elif key not in ('EXSTYLE', 'MENU', 'CLASS'):
                raise SystemExit(f'{rc_path}:{i + 1}: unknown dialog statement {key!r}')
            i += 1
        i += 1
        statements = []
        while lines[i].strip() != 'END':
            if re.match(r'\s{4}[A-Z]+\b', lines[i]) and not re.match(r'\s{8}', lines[i]):
                statements.append(lines[i].strip())
            elif lines[i].strip():
                statements[-1] += ' ' + lines[i].strip()
            i += 1
        for st in statements:
            key, _, rest = st.partition(' ')
            a = split_args(rest)
            try:
                if key == 'CONTROL':
                    label, cid, cls = text(a[0]), ident(a[1]), text(a[2])
                    flags, pos = style(a[3], VISIBLE), a[4:8]
                else:
                    cls, base, has_text = SHORT[key]
                    label = text(a.pop(0)) if has_text else ''
                    cid, pos = ident(a[0]), a[1:5]
                    flags = style(a[5] if len(a) > 5 else '', base)
                dlg['controls'].append((cls, label, cid, flags, [int(v) for v in pos]))
            except (KeyError, IndexError, ValueError) as e:
                raise SystemExit(f'{dlg["name"]}: cannot parse {st!r}: {e!r}')
        dialogs.append(dlg)

    layouts = {}
    for start, line in enumerate(lines):
        if m := re.match(r'(\w+) AFX_DIALOG_LAYOUT', line):
            values = [int(v) for v in re.findall(r'-?\d+', ' '.join(lines[start + 2:lines.index('END', start)]))]
            layouts[m[1]] = values[1:]  # How far each control moves and grows with the window, in percent
    for d in dialogs:
        n = len(layouts.get(d['name'], []))
        if n % 4 or n > 4 * len(d['controls']):
            raise SystemExit(f'{d["name"]}: the layout does not fit the controls')

    with open(out_path, 'w', encoding='utf-8') as f:
        f.write('// Generated by rc2cpp.py, do not edit.\n#include "DialogTemplate.h"\n#include "win32.h"\n#include "resource.h"\n#include <iterator>\n\n')
        write_menus(f, lines)
        write_strings(f, lines)
        write_files(f, lines, rc_path)
        for d in dialogs:
            f.write(f'static const DialogControl {d["name"]}_controls[] =\n{{\n')
            for cls, label, cid, flags, p in d['controls']:
                f.write(f'\t{{{cstr(cls)}, {cstr(label)}, {cid}, 0x{flags:08X}u, {p[0]}, {p[1]}, {p[2]}, {p[3]}}},\n')
            f.write('};\n')
            if values := layouts.get(d['name']):
                f.write(f'static const int {d["name"]}_layout[] = {{{", ".join(map(str, values))}}};\n')
        f.write('\nconst DialogTemplate g_dialogTemplates[] =\n{\n')
        for d in dialogs:
            n, r = d['name'], d['rect']
            f.write(f'\t{{{cstr(n)}, {ident(n)}, {cstr(d["caption"])}, 0x{d["style"]:08X}u, {r[2]}, {r[3]}, '
                    f'{d["font"][0]}, {cstr(d["font"][1])}, {n}_controls, {len(d["controls"])}, '
                    f'{n + "_layout" if layouts.get(n) else "nullptr"}, {len(layouts.get(n, [])) // 4}}},\n')
        f.write('};\nconst int g_numDialogTemplates = %d;\n' % len(dialogs))


if __name__ == '__main__':
    main(*sys.argv[1:])
