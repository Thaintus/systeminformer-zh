"""Close only a GUI whose full identity matches a successful search capture."""
import argparse, ctypes as C, json, time
from ctypes import wintypes as W
from datetime import datetime, timezone
from pathlib import Path
import ui_native as ui
from gui_process_identity import identity, api, k

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--queries', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
queries = json.loads(a.queries.read_text(encoding='utf-8-sig'))
assert queries['passed']
original = queries['process']
pid = original['pid']
assert identity(pid) == original
handle = api(k, 'OpenProcess', W.HANDLE, [W.DWORD, W.BOOL, W.DWORD])(0x101000, False, pid)
assert handle
wait = api(k, 'WaitForSingleObject', W.DWORD, [W.HANDLE, W.DWORD])
report = {'process': original, 'started_utc': datetime.now(timezone.utc).isoformat(),
          'actions': [], 'exited': False, 'forced_termination': False}


def windows():
    rows = []
    callback = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)

    @callback
    def visit(hwnd, unused):
        owner = W.DWORD()
        ui.getpid(hwnd, C.byref(owner))
        if owner.value == pid:
            title = C.create_unicode_buffer(512)
            ui.gettext(hwnd, title, len(title))
            rows.append({'window': hwnd, 'title': title.value})
        return True

    ui.api(ui.u, 'EnumWindows', W.BOOL, [callback, W.LPARAM])(visit, 0)
    return rows


def close(row):
    assert wait(handle, 0) == 258 and identity(pid) == original
    assert row in windows(), 'Window changed'
    assert ui.post(row['window'], 0x0010, 0, 0)
    report['actions'].append({'action': 'WM_CLOSE', **row})
    time.sleep(.5)


try:
    report['windows_before'] = windows()
    options = [w for w in report['windows_before'] if w['window'] == queries['window'] and w['title'] in {'Options', '选项'}]
    assert len(options) == 1
    close(options[0])
    remaining = windows()
    mains = [w for w in remaining if w['title'].startswith('System Informer')]
    assert len(mains) == 1, remaining
    close(mains[0])
    report['exited'] = wait(handle, 10000) == 0
    report['windows_after'] = windows()
    report['completed_utc'] = datetime.now(timezone.utc).isoformat()
    a.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    assert report['exited'] and not report['windows_after'], report
    print(json.dumps(report, ensure_ascii=False, indent=2))
finally:
    api(k, 'CloseHandle', W.BOOL, [W.HANDLE])(handle)
