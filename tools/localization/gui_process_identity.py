"""Read process identity without WMI; used only for isolated GUI evidence."""
import ctypes as C
from ctypes import wintypes as W
from datetime import datetime, timezone

k = C.WinDLL('kernel32', use_last_error=True)
n = C.WinDLL('ntdll')


def api(lib, name, result, args):
    f = getattr(lib, name)
    f.restype, f.argtypes = result, args
    return f


def identity(pid):
    handle = api(k, 'OpenProcess', W.HANDLE, [W.DWORD, W.BOOL, W.DWORD])(0x1000, False, pid)
    if not handle:
        raise C.WinError(C.get_last_error())
    try:
        image = C.create_unicode_buffer(32768)
        size = W.DWORD(len(image))
        assert api(k, 'QueryFullProcessImageNameW', W.BOOL, [W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)])(handle, 0, image, C.byref(size))
        times = [W.FILETIME() for _ in range(4)]
        assert api(k, 'GetProcessTimes', W.BOOL, [W.HANDLE] + [C.POINTER(W.FILETIME)] * 4)(handle, *[C.byref(t) for t in times])
        ticks = (times[0].dwHighDateTime << 32) | times[0].dwLowDateTime
        query = api(n, 'NtQueryInformationProcess', W.LONG, [W.HANDLE, W.ULONG, W.LPVOID, W.ULONG, C.POINTER(W.ULONG)])
        needed = W.ULONG()
        query(handle, 60, None, 0, C.byref(needed))
        assert 0 < needed.value < 1024 * 1024
        buffer = C.create_string_buffer(needed.value)
        status = query(handle, 60, buffer, len(buffer), C.byref(needed))
        assert status >= 0, hex(status & 0xffffffff)

        class UnicodeString(C.Structure):
            _fields_ = [('length', W.USHORT), ('maximum', W.USHORT), ('buffer', W.LPVOID)]

        command = UnicodeString.from_buffer(buffer)
        return {'pid': pid, 'image': image.value, 'creation_filetime': ticks,
                'created_utc': datetime.fromtimestamp(ticks / 10000000 - 11644473600, timezone.utc).isoformat(),
                'command_line': C.wstring_at(command.buffer, command.length // 2)}
    finally:
        api(k, 'CloseHandle', W.BOOL, [W.HANDLE])(handle)


if __name__ == '__main__':
    import json, sys
    print(json.dumps([identity(int(pid)) for pid in sys.argv[1:]], ensure_ascii=False, indent=2))
