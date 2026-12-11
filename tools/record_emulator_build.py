"""Record the test engine separately from the ROM's source provenance."""
from pathlib import Path
import hashlib
import json
import os
import subprocess
from aros_patches import ROOT, validate, git

source=Path(os.environ.get('FS_UAE_SOURCE_DIR','/home/jsopanen/.cache/amigarom/fs-uae-deadline-source'))
patches=sorted((ROOT/'emulator-patches').glob('[0-9][0-9][0-9][0-9]-*.patch'))
revision=git(source,'rev-parse','HEAD')
assert revision=='4ae7ddaec50b567ed80d71ffbff067cb58e945a3'
validate(source,patches=patches)
binary=source/'fs-uae'
record={'source_repository':'https://github.com/FrodeSolheim/fs-uae.git','source_revision':revision,
        'version':subprocess.check_output([str(binary),'--version'],text=True).strip(),
        'binary':str(binary),'binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),
        'patches':[{'path':str(p.relative_to(ROOT)),'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in patches],
        'configure_arguments':['--disable-jit'],
        'compiler':subprocess.check_output(['g++','--version'],text=True).splitlines()[0],
        'recipe':'tools/build_fs_uae.sh','license':'FS-UAE GPL v2; modified LSI53C710 source retains its LGPL notice. Separate from AROS ROM patches.',
        'scope':'Prior cache/DMA/IRQ fixes plus independent AMIGAROM_STRESS_TEST slow controller-status publication and shared PORTS pulse trains. All four fixture flags (STORAGE, DMA, IRQ, STRESS) are disabled in ordinary regressions.'}
Path(os.environ.get('FS_UAE_MANIFEST',str(ROOT/'analysis/emulator/emulator-deadline-build.json'))).write_text(json.dumps(record,indent=2))
print(json.dumps(record,indent=2))
