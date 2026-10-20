"""Capture all existing first-party options sections in one explicitly selected process.
Only selects existing tree items; it never clicks controls or invokes product actions.
"""
import argparse,ctypes as C,json,subprocess,sys,time
from pathlib import Path
import ui_native as ui
from ctypes import wintypes as W
p=argparse.ArgumentParser();p.add_argument('--snapshot',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
d=json.loads(a.snapshot.read_text(encoding='utf-8-sig'));pid=d['ProcessId']
windows=[e for e in d['Elements'] if e['Type']=='ControlType.Window' and e['Name'] in {'Options','选项'}];assert len(windows)==1
hwnd=windows[0]['Handle'];owner=W.DWORD();ui.getpid(hwnd,C.byref(owner));assert owner.value==pid
header=(Path(__file__).resolve().parents[2]/'SystemInformer/resource.h').read_text(encoding='utf-8-sig');import re
control=re.search(r'#define\s+IDC_SECTIONTREE\s+(\d+)',header)[1]
trees=[e for e in d['Elements'] if e['Id']==control and ui.api(ui.u,'IsChild',W.BOOL,[W.HWND,W.HWND])(hwnd,e['Handle'])];assert len(trees)==1
tree=trees[0]['Handle'];buf=C.create_unicode_buffer(64);ui.api(ui.u,'GetClassNameW',C.c_int,[W.HWND,W.LPWSTR,C.c_int])(tree,buf,64);assert buf.value=='SysTreeView32'
send=ui.api(ui.u,'SendMessageTimeoutW',C.c_size_t,[W.HWND,W.UINT,W.WPARAM,W.LPARAM,W.UINT,W.UINT,C.POINTER(C.c_size_t)])
def message(msg,w,l):
 result=C.c_size_t();assert send(tree,msg,w,l,2,5000,C.byref(result));return result.value
items=[]
def walk(item):
 while item:
  assert len(items)<100;items.append(item);walk(message(0x110a,4,item));item=message(0x110a,1,item)
walk(message(0x110a,0,0));assert items
a.output.mkdir(parents=True,exist_ok=False);report={'pid':pid,'window':hwnd,'dpi':ui.api(ui.u,'GetDpiForWindow',W.UINT,[W.HWND])(hwnd),'tree_items':len(items),'pages':[]}
for index,item in enumerate(items):
 ui.getpid(hwnd,C.byref(owner));assert owner.value==pid
 assert message(0x110b,9,item);message(0x1114,0,item);time.sleep(.1)
 target=a.output/f'{index:02d}.json'
 subprocess.run([sys.executable,'-X','utf8',str(Path(__file__).with_name('ui_snapshot.py')),'--pid',str(pid),'--output',str(target)],check=True,capture_output=True)
 fresh=json.loads(target.read_text(encoding='utf-8'));names=[e['Name'] for e in fresh['Elements'] if e['Name'] and e['Handle'] and ui.api(ui.u,'IsChild',W.BOOL,[W.HWND,W.HWND])(hwnd,e['Handle'])]
 ui.capture(hwnd,a.output/f'{index:02d}.png');report['pages'].append({'index':index,'tree_item':item,'names':names,'snapshot':target.name,'image':f'{index:02d}.png'})
 (a.output/'index.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(index,names[:3],flush=True)
