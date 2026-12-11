"""Export current AROS changes relative to the immutable first storage build."""
import os
from pathlib import Path
import tempfile
import subprocess
import argparse
from aros_patches import ROOT, git

source=Path(os.environ.get('AROS_SOURCE_DIR','/home/jsopanen/.cache/amigarom/aros-source'))
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--number',type=int,default=10)
number=parser.parse_args().number
with tempfile.TemporaryDirectory(prefix='amigarom-extended-') as directory:
    env=dict(os.environ,GIT_INDEX_FILE=str(Path(directory)/'index'))
    git(source,'read-tree','HEAD',env=env)
    for path in sorted((ROOT/'patches').glob('[0-9][0-9][0-9][0-9]-*.patch')):
        if int(path.name[:4]) < number:
            git(source,'apply','--cached',str(path),env=env)
    baseline=git(source,'write-tree',env=env)
    git(source,'add','-A','--','.',env=env)
    patch=subprocess.check_output(['git','-C',str(source),'diff','--cached','--binary',baseline],env=env)
    name={3:'audio-media-multi-scsi',4:'media-coherence-completion',5:'disc-change-notifications',6:'cdvdfs-generation-check',7:'cdvdfs-empty-drive-remount',8:'cd32-response-completion',9:'cd32-packet-boundaries',10:'apl-cdfs-replacement',11:'cdfs-classic-compatibility',12:'cdfs-lock-handle',13:'a3000-model-detection',14:'a4000t-native-ncr',15:'a4000t-ncr-register-window',16:'ncr-on-demand-unit-state',17:'storage-flush-recovery',18:'storage-worker-cancellation',19:'storage-interrupt-completion',20:'scsi-configurable-deadlines',21:'mmu-safe-warm-reset'}[number]
    (ROOT/'patches'/f'{number:04d}-{name}.patch').write_bytes(patch)
    directory=ROOT/'emulator-patches'
    directory.mkdir(exist_ok=True)
    emulator=source.parent/'fs-uae-source'
    patch=subprocess.check_output(['git','-C',str(emulator),'diff','--binary','HEAD','--','src/akiko.cpp'])
    (directory/'0001-akiko-media-cache.patch').write_bytes(patch)
    backend=['src/a2091.cpp','src/cfgfile.cpp','src/hardfile.cpp','src/include/a2091.h','src/include/filesys.h']
    patch=subprocess.check_output(['git','-C',str(emulator),'diff','--binary','HEAD','--',*backend])
    if patch:
        (directory/'0002-wd-multi-lun.patch').write_bytes(patch)
    print('Exported AROS and FS-UAE patches')
