"""Refresh machine coverage counts after a successful complete portable run.

STATUS.md and REMAINING.md are human acceptance records and are never replaced
by counts or inferred GUI/native success. Native outcomes require their own logs.
"""
import argparse,collections,csv,hashlib,json,re
from datetime import datetime,timezone
from localize import ROOT,resolved_catalog,context_catalog

def main():
 p=argparse.ArgumentParser();p.add_argument('--test-log',type=__import__('pathlib').Path,default=ROOT/'localization/validation/python-checks.txt');a=p.parse_args();log=a.test_log.read_text(encoding='utf-8-sig',errors='replace');matches=re.findall(r'Ran (\d+) tests in ([\d.]+)s',log)
 if not matches or '\nOK\n' not in log or 'Portable checks passed.' not in log or 'FAILED (' in log:raise SystemExit('A successful full validate.py log is required; acceptance records were not changed.')
 inventories={};lines=['# Generated coverage counts','','Counts describe the checked inventories, not complete runtime/UI coverage. See STATUS.md and REMAINING.md for acceptance.','']
 for path in sorted((ROOT/'localization').glob('*inventory.csv')):
  with path.open(encoding='utf-8-sig',newline='') as f:
   rows=list(csv.DictReader(f))
  column=next((c for c in ['status','source_review','review_status'] if rows and c in rows[0]),None)
  counts=dict(collections.Counter(r[column] for r in rows)) if column else {}
  inventories[path.name]={'rows':len(rows),'status_column':column,'counts':counts}
  lines.append(f'- [{path.name}]({path.name}): {len(rows)} rows'+(f'; {counts}' if counts else ''))
 outcome={'recorded_utc':datetime.now(timezone.utc).isoformat(),'coverage_claim':'Source inventories plus explicitly recorded native and GUI checks; full runtime matrix remains open.','portable':{'tests':int(matches[-1][0]),'seconds':float(matches[-1][1]),'exit_code':0,'log':str(a.test_log.relative_to(ROOT)),'sha256':hashlib.sha256(a.test_log.read_bytes()).hexdigest()},'catalog':{'ordinary':len(resolved_catalog()),'context_entries':sum(len(v) for v in context_catalog().values())},'inventories':inventories,'acceptance':['localization/STATUS.md','localization/REMAINING.md','localization/SHARED-NAMES.md','localization/validation/native-results.json','localization/validation/GUI-ACCEPTANCE.md']}
 (ROOT/'localization/COVERAGE.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
 (ROOT/'localization/validation/stage-outcome.json').write_text(json.dumps(outcome,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print('Coverage counts refreshed; human/native/GUI acceptance records preserved.')
if __name__=='__main__':main()
