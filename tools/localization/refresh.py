"""Regenerate reviewed localization artifacts without marking C/C++ source."""
import subprocess
import sys

from localize import ROOT
from validate import CHECKS


def main():
    scripts = [script for script, _ in CHECKS if script != 'test_localization.py'] + ['audit.py']
    for script in scripts:
        print('Generating ' + script, flush=True)
        subprocess.run([sys.executable, '-X', 'utf8', str(ROOT / 'tools/localization' / script)],
                       cwd=ROOT, check=True)
    print('Artifacts regenerated. Run validate.py separately; native/GUI acceptance remains required.', flush=True)


if __name__ == '__main__':
    main()
