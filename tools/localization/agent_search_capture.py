"""Verify a native Edit and actual TreeNew filtering in an isolated GUI.
Never enables MCP, connects a client, invokes tools, or changes permissions.
"""
import argparse
import ctypes as C
from ctypes import wintypes as W
from datetime import datetime
import json
from pathlib import Path
import re
import subprocess
import sys
import time
import ui_native as ui
from gui_process_identity import identity

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--matrix', type=Path, required=True)
p.add_argument('--snapshot', type=Path, required=True)
p.add_argument('--process-record', type=Path, required=True)
p.add_argument('--language', choices=['cn', 'en'], required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
m = json.loads(a.matrix.read_text(encoding='utf-8-sig'))
d = json.loads(a.snapshot.read_text(encoding='utf-8-sig'))
record = json.loads(a.process_record.read_text(encoding='utf-8-sig'))
pid, hwnd = m['pid'], m['window']
assert pid == d['ProcessId'] == record['ProcessId']
root = Path(__file__).resolve().parents[2]
original = identity(pid)
assert Path(original['image']).resolve() == root / 'bin/Release64/SystemInformer.exe'
assert abs((datetime.fromisoformat(original['created_utc']) - datetime.fromisoformat(record['StartedUtc'].replace('Z', '+00:00'))).total_seconds()) < .1
assert '-nokph' in original['command_line'] and '-newinstance' in original['command_line']
assert '"' + record['Settings'] + '"' in original['command_line']
assert Path(record['Settings']).resolve().parent == root / 'localization/validation'

owner = W.DWORD()
is_child = ui.api(ui.u, 'IsChild', W.BOOL, [W.HWND, W.HWND])
is_visible = ui.api(ui.u, 'IsWindowVisible', W.BOOL, [W.HWND])
get_class = ui.api(ui.u, 'GetClassNameW', C.c_int, [W.HWND, W.LPWSTR, C.c_int])
get_id = ui.api(ui.u, 'GetDlgCtrlID', C.c_int, [W.HWND])
send = ui.api(ui.u, 'SendMessageTimeoutW', C.c_size_t, [W.HWND, W.UINT, W.WPARAM, W.LPARAM, W.UINT, W.UINT, C.POINTER(C.c_size_t)])


def owned(handle):
    assert identity(pid) == original, 'Process identity changed'
    ui.getpid(handle, C.byref(owner))
    assert owner.value == pid
    assert handle == hwnd or is_child(hwnd, handle)


def message(handle, code, w=0, l=0):
    owned(handle)
    result = C.c_size_t()
    assert send(handle, code, w, l, 2, 5000, C.byref(result)), hex(code)
    return result.value


def controls():
    rows = []
    callback = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)

    @callback
    def visit(handle, unused):
        name = C.create_unicode_buffer(256)
        get_class(handle, name, len(name))
        rows.append({'handle': handle, 'class': name.value, 'id': get_id(handle),
                     'visible': bool(is_visible(handle))})
        return True

    ui.api(ui.u, 'EnumChildWindows', W.BOOL, [W.HWND, callback, W.LPARAM])(hwnd, visit, 0)
    return rows


def one(rows, control, cls):
    matches = [r for r in rows if r['id'] == control and r['class'] == cls and r['visible']]
    assert len(matches) == 1, (control, cls, matches)
    owned(matches[0]['handle'])
    return matches[0]['handle']


def text(handle):
    buffer = C.create_unicode_buffer(1024)
    message(handle, 0x000d, len(buffer), C.cast(buffer, C.c_void_p).value)
    return buffer.value


owned(hwnd)
tree = one(controls(), 1393, 'SysTreeView32')
assert message(tree, 0x110b, 9, m['pages'][5]['tree_item'])
time.sleep(.2)
native = controls()
header = (root / 'plugins/AgentTools/resource.h').read_text(encoding='utf-8-sig')


def control_id(name):
    return int(re.search(r'#define\s+' + name + r'\s+(\d+)', header)[1])


edit = one(native, control_id('IDC_SEARCH'), 'Edit')
listing = one(native, control_id('IDC_TOOLS'), 'PhTreeNew')
enabled = one(native, control_id('IDC_ENABLED'), 'Button')
status = one(native, control_id('IDC_STATUS'), 'Static')
assert message(enabled, 0x00f0) == 0, 'MCP must remain disabled'
assert text(status) in {'服务器已停止。', 'Server stopped.'}, text(status)
# Only a scalar read; no cross-process private-pointer messages.
tree_header = (root / 'phlib/include/treenew.h').read_text(encoding='utf-8-sig')
offset = int(re.search(r'#define TNM_GETFLATNODECOUNT \(WM_USER \+ (\d+)\)', tree_header)[1])
count_message = 0x400 + offset
a.output.mkdir(parents=True, exist_ok=False)


def snapshot(name):
    path = a.output / (name + '.json')
    subprocess.run([sys.executable, '-X', 'utf8', str(Path(__file__).with_name('ui_snapshot.py')),
                    '--pid', str(pid), '--output', str(path)], capture_output=True, check=True)
    return json.loads(path.read_text(encoding='utf-8'))


def set_query(query):
    buffer = C.create_unicode_buffer(query)
    assert message(edit, 0x000c, 0, C.cast(buffer, C.c_void_p).value)
    assert text(edit) == query, 'Text did not enter the native Edit'
    time.sleep(.4)


set_query('')
snapshot('before')
baseline = message(listing, count_message)
assert baseline > 1
report = {'process': original, 'language': a.language, 'window': hwnd,
          'edit': {'handle': edit, 'class': 'Edit', 'id': control_id('IDC_SEARCH')},
          'list': {'handle': listing, 'class': 'PhTreeNew', 'count_message': count_message},
          'baseline_rows': baseline, 'server_status': text(status), 'mcp_enabled': False,
          'cases': [], 'passed': False}

for name, query, expected in [('chinese', '获取 TPM 信息', 1 if a.language == 'cn' else 0),
                              ('english', 'Get TPM information', 1),
                              ('protocol', 'get_tpm_info', 1),
                              ('no-match', '__closeout_no_such_tool_91e2__', 0),
                              ('cleared', '', baseline)]:
    set_query(query)
    actual = message(listing, count_message)
    snapshot(name)
    ui.capture(hwnd, a.output / (name + '.png'))
    case = {'case': name, 'query': query, 'observed_query': text(edit),
            'expected_rows': expected, 'actual_rows': actual, 'passed': actual == expected,
            'snapshot': name + '.json', 'image': name + '.png'}
    report['cases'].append(case)
    (a.output / 'queries.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    assert actual == expected, case
    assert message(enabled, 0x00f0) == 0 and text(status) == report['server_status']
    print(json.dumps(case, ensure_ascii=False), flush=True)

report['passed'] = True
(a.output / 'queries.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
