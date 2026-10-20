"""Inspect/capture only the explicitly selected project window with Win32 APIs."""
import argparse,ctypes as C,json,re
from ctypes import wintypes as W
from pathlib import Path
from PIL import Image

u=C.WinDLL('user32',use_last_error=True);g=C.WinDLL('gdi32',use_last_error=True)
def api(lib,name,restype,args):
 f=getattr(lib,name);f.restype=restype;f.argtypes=args;return f
# Capture physical pixels at the target window's actual DPI, not the calling
# Python process's virtualized 96-DPI rectangle.
api(u,'SetProcessDpiAwarenessContext',W.BOOL,[W.HANDLE])(W.HANDLE(-4))
getpid=api(u,'GetWindowThreadProcessId',W.DWORD,[W.HWND,C.POINTER(W.DWORD)])
gettext=api(u,'GetWindowTextW',C.c_int,[W.HWND,W.LPWSTR,C.c_int])
textlen=api(u,'GetWindowTextLengthW',C.c_int,[W.HWND])
getmenu=api(u,'GetMenu',W.HMENU,[W.HWND]);menucount=api(u,'GetMenuItemCount',C.c_int,[W.HMENU])
menustr=api(u,'GetMenuStringW',C.c_int,[W.HMENU,W.UINT,W.LPWSTR,C.c_int,W.UINT])
submenu=api(u,'GetSubMenu',W.HMENU,[W.HMENU,C.c_int]);menuid=api(u,'GetMenuItemID',W.UINT,[W.HMENU,C.c_int])
getrect=api(u,'GetWindowRect',W.BOOL,[W.HWND,C.POINTER(W.RECT)])
post=api(u,'PostMessageW',W.BOOL,[W.HWND,W.UINT,W.WPARAM,W.LPARAM])
def menu_items(menu):
 rows=[]
 for index in range(max(0,menucount(menu))):
  size=menustr(menu,index,None,0,0x400);buf=C.create_unicode_buffer(size+1);menustr(menu,index,buf,len(buf),0x400)
  child=submenu(menu,index)
  rows.append({'text':buf.value,'id':menuid(menu,index),'children':menu_items(child) if child else []})
 return rows
def capture(hwnd,path,method="window"):
 rect=W.RECT();assert getrect(hwnd,C.byref(rect));width=rect.right-rect.left;height=rect.bottom-rect.top
 assert 0<width<10000 and 0<height<10000
 getdc=api(u,'GetWindowDC',W.HDC,[W.HWND]);release=api(u,'ReleaseDC',C.c_int,[W.HWND,W.HDC])
 dc=getdc(hwnd);make=api(g,'CreateCompatibleDC',W.HDC,[W.HDC]);mem=make(dc)
 bitmap=api(g,'CreateCompatibleBitmap',W.HBITMAP,[W.HDC,C.c_int,C.c_int])(dc,width,height)
 select=api(g,'SelectObject',W.HANDLE,[W.HDC,W.HANDLE]);old=select(mem,bitmap)
 try:
  if method == 'window':
   assert api(u,'PrintWindow',W.BOOL,[W.HWND,W.HDC,W.UINT])(hwnd,mem,2)
  else:
   # Read only the selected window's physical on-screen rectangle. Caller must
   # bring its own test window forward and check overlap before accepting QA.
   screen=dc if method == 'window-dc' else api(u,'GetDC',W.HDC,[W.HWND])(None)
   if not screen:raise C.WinError(C.get_last_error())
   try:
    if not api(g,'BitBlt',W.BOOL,[W.HDC,C.c_int,C.c_int,C.c_int,C.c_int,W.HDC,C.c_int,C.c_int,W.DWORD])(mem,0,0,width,height,screen,0 if method == 'window-dc' else rect.left,0 if method == 'window-dc' else rect.top,0x00CC0020):raise C.WinError(C.get_last_error())
   finally:
    if method != 'window-dc':release(None,screen)
  select(mem,old)
  class HEADER(C.Structure):
   _fields_=[('size',W.DWORD),('width',W.LONG),('height',W.LONG),('planes',W.WORD),('bits',W.WORD),('compression',W.DWORD),('image',W.DWORD),('x',W.LONG),('y',W.LONG),('colors',W.DWORD),('important',W.DWORD)]
  header=HEADER(40,width,-height,1,32,0,width*height*4,0,0,0,0);pixels=C.create_string_buffer(width*height*4)
  assert api(g,'GetDIBits',C.c_int,[W.HDC,W.HBITMAP,W.UINT,W.UINT,W.LPVOID,W.LPVOID,W.UINT])(mem,bitmap,0,height,pixels,C.byref(header),0)==height
  Image.frombytes('RGB',(width,height),pixels.raw,'raw','BGRX').save(path)
 finally:
  select(mem,old);api(g,'DeleteObject',W.BOOL,[W.HANDLE])(bitmap);api(g,'DeleteDC',W.BOOL,[W.HDC])(mem);release(hwnd,dc)

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--snapshot',required=True,type=Path);p.add_argument('--output',required=True,type=Path);p.add_argument('--capture-method',choices=['window','screen','window-dc'],default='window');p.add_argument('--options',action='store_true');p.add_argument('--window-title');p.add_argument('--resource-header',type=Path,default=Path(__file__).resolve().parents[2]/'SystemInformer/resource.h');p.add_argument('--language-index',type=int,choices=[0,1]);p.add_argument('--decline-restart',action='store_true');p.add_argument('--cancel-selection',action='store_true');a=p.parse_args()
 data=json.loads(a.snapshot.read_text(encoding='utf-8-sig'));windows=[e for e in data['Elements'] if e['Type']=='ControlType.Window' and (a.window_title is None or e['Name']==a.window_title)];assert len(windows)==1
 hwnd=windows[0]['Handle'];pid=W.DWORD();getpid(hwnd,C.byref(pid));assert pid.value==data['ProcessId']
 ischild=api(u,'IsChild',W.BOOL,[W.HWND,W.HWND]);data['Elements']=[e for e in data['Elements'] if e['Handle']==hwnd or (e['Handle'] and ischild(hwnd,e['Handle']))]
 rows=menu_items(getmenu(hwnd));a.output.with_suffix('.menus.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');capture(hwnd,a.output,a.capture_method)
 print(json.dumps({'process':pid.value,'window':hwnd,'image':str(a.output),'root_menus':[(r['id'],r['text']) for r in rows]},ensure_ascii=False))
 if a.decline_restart:
  buttons=[e for e in data['Elements'] if e['Id']=='CommandButton_7'];assert len(buttons)==1
  getpid(buttons[0]['Handle'],C.byref(pid));assert pid.value==data['ProcessId']
  assert post(buttons[0]['Handle'],0xf5,0,0)
  print('Declined immediate restart in the observed test dialog.')
 if a.language_index is not None:
  resource=a.resource_header.read_text(encoding='utf-8-sig')
  control_id=re.search(r'#define\s+IDC_INTERFACE_LANGUAGE\s+(\d+)',resource)[1]
  combos=[e for e in data['Elements'] if e['Id']==control_id];buttons=[e for e in data['Elements'] if e['Id']==('2' if a.cancel_selection else '1') and e['Name'] in ({'取消','Cancel'} if a.cancel_selection else {'关闭','Close','确定','OK'})]
  assert len(combos)==1 and len(buttons)==1
  send=api(u,'SendMessageTimeoutW',C.c_size_t,[W.HWND,W.UINT,W.WPARAM,W.LPARAM,W.UINT,W.UINT,C.POINTER(C.c_size_t)])
  combo=combos[0]['Handle'];selected=C.c_size_t();count=C.c_size_t()
  getpid(combo,C.byref(pid));assert pid.value==data['ProcessId']
  assert send(combo,0x146,0,0,2,2000,C.byref(count)) and count.value==2
  assert send(combo,0x147,0,0,2,2000,C.byref(selected))
  before=selected.value
  assert send(combo,0x14e,a.language_index,0,2,2000,C.byref(selected)) and selected.value==a.language_index
  getpid(buttons[0]['Handle'],C.byref(pid));assert pid.value==data['ProcessId']
  assert post(buttons[0]['Handle'],0xf5,0,0)
  print(json.dumps({'language_before':before,'language_selected':a.language_index,'close_button':buttons[0]['Name']}))
 if a.options:
  def ids(items):
   for item in items:yield item['id'];yield from ids(item['children'])
  # The native menu has lazy placeholder submenus. Initialize the actual
  # observed first popup before reading its command IDs; do not infer captions.
  popup=submenu(getmenu(hwnd),0);result=C.c_size_t()
  send=api(u,'SendMessageTimeoutW',C.c_size_t,[W.HWND,W.UINT,W.WPARAM,W.LPARAM,W.UINT,W.UINT,C.POINTER(C.c_size_t)])
  assert send(hwnd,0x117,popup,0,2,2000,C.byref(result))
  rows=menu_items(getmenu(hwnd));a.output.with_suffix('.menus.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
  resource=a.resource_header.read_text(encoding='utf-8-sig')
  command=int(re.search(r'#define\s+ID_HACKER_OPTIONS\s+(\d+)',resource)[1]);assert command in set(ids(rows)), 'Options command is absent from the observed native menu'
  assert send(hwnd,0x125,popup,0,2,2000,C.byref(result))
  assert post(hwnd,0x111,command,0)
  print('Posted the observed Options command to the owned test process.')

if __name__=='__main__':main()
