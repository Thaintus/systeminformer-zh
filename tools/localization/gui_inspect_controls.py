"""Read native child classes for one process-owned evidence window."""
import argparse, ctypes as C, json
from ctypes import wintypes as W
import ui_native as ui
from gui_process_identity import identity

p = argparse.ArgumentParser()
p.add_argument('--pid', type=int, required=True)
p.add_argument('--window', type=int, required=True)
a = p.parse_args()
owner = W.DWORD()
ui.getpid(a.window, C.byref(owner))
assert owner.value == a.pid
getclass = ui.api(ui.u, 'GetClassNameW', C.c_int, [W.HWND, W.LPWSTR, C.c_int])
getid = ui.api(ui.u, 'GetDlgCtrlID', C.c_int, [W.HWND])
parent = ui.api(ui.u, 'GetParent', W.HWND, [W.HWND])
visible = ui.api(ui.u, 'IsWindowVisible', W.BOOL, [W.HWND])
callback = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
rows = []

@callback
def visit(hwnd, unused):
    cls, text = C.create_unicode_buffer(256), C.create_unicode_buffer(512)
    getclass(hwnd, cls, len(cls))
    ui.gettext(hwnd, text, len(text))
    rows.append(dict(handle=hwnd, parent=parent(hwnd), cls=cls.value,
                     id=getid(hwnd), text=text.value, visible=bool(visible(hwnd))))
    return True

ui.api(ui.u, 'EnumChildWindows', W.BOOL, [W.HWND, callback, W.LPARAM])(a.window, visit, 0)
print(json.dumps({'process': identity(a.pid), 'controls': rows}, ensure_ascii=False, indent=2))
