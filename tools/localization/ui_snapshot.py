"""Read one explicitly selected process with Microsoft UI Automation."""
import argparse,json,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--pid',type=int,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
assert a.pid>0
script=r'''Add-Type -AssemblyName UIAutomationClient;
$c=New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, PID_VALUE);
$ws=[System.Windows.Automation.AutomationElement]::RootElement.FindAll([System.Windows.Automation.TreeScope]::Children,$c);
$rows=@();foreach($w in $ws){foreach($e in $w.FindAll([System.Windows.Automation.TreeScope]::Subtree,[System.Windows.Automation.Condition]::TrueCondition)){$v=$e.Current;$rows += [pscustomobject]@{Name=$v.Name;Id=$v.AutomationId;Type=$v.ControlType.ProgrammaticName;Handle=$v.NativeWindowHandle;Offscreen=$v.IsOffscreen;Width=$v.BoundingRectangle.Width;Height=$v.BoundingRectangle.Height}}};
@{ProcessId=PID_VALUE;Elements=$rows}|ConvertTo-Json -Depth 4'''
script=script.replace('PID_VALUE',str(a.pid))
# Windows PowerShell stdout uses its console codepage unless explicitly set.
# Emit through UTF-8 to preserve names without any execution-policy changes.
script='[Console]::OutputEncoding=[System.Text.UTF8Encoding]::new($false);'+script
r=subprocess.run(['powershell.exe','-NoProfile','-Command',script],capture_output=True,check=True)
data=json.loads(r.stdout.decode('utf-8-sig'));a.output.write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps({'process':a.pid,'elements':len(data['Elements']),'windows':[e['Name'] for e in data['Elements'] if e['Type']=='ControlType.Window']},ensure_ascii=False))
