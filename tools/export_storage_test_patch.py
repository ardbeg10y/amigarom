"""Export the opt-in storage test backend separately from ROM changes."""
from pathlib import Path
import os
import tempfile
import subprocess
import argparse
from aros_patches import ROOT,git
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--number',type=int,default=7,choices=(3,4,5,6,7))
number=parser.parse_args().number
source=Path('/home/jsopanen/.cache/amigarom/'+('fs-uae-deadline-source' if number==7 else 'fs-uae-irq-source' if number==6 else 'fs-uae-cancel-source' if number==5 else 'fs-uae-storage-source'))
with tempfile.TemporaryDirectory(prefix='amigarom-test-engine-') as directory:
    env=dict(os.environ,GIT_INDEX_FILE=str(Path(directory)/'index'))
    git(source,'read-tree','HEAD',env=env)
    for path in sorted((ROOT/'emulator-patches').glob('[0-9][0-9][0-9][0-9]-*.patch')):
        if int(path.name[:4])<number: git(source,'apply','--cached',str(path),env=env)
    tree=git(source,'write-tree',env=env)
    git(source,'add','-A','--','.',env=env)
    patch=subprocess.check_output(['git','-C',str(source),'diff','--cached','--binary',tree],env=env)
    name={3:'storage-fault-cache-tests',4:'storage-retry-exhaustion',5:'active-dma-faults',6:'storage-interrupt-wire-tests',7:'slow-status-interrupt-stress'}[number]
    (ROOT/f'emulator-patches/{number:04d}-{name}.patch').write_bytes(patch)
print('Exported storage cache/fault test engine patch')
