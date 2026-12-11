"""Record the native storage source changes using an isolated Git index."""
from pathlib import Path
import os
import tempfile
import subprocess
from aros_patches import ROOT, git

source = Path(os.environ.get('AROS_SOURCE_DIR', '/home/jsopanen/.cache/amigarom/aros-source'))
paths = ['arch/m68k-amiga/boot/mmakefile.src',
         'arch/m68k-amiga/devs/cd/mmakefile.src',
         'arch/m68k-amiga/devs/cd/cdtv.c',
         'arch/m68k-amiga/devs/scsi_a3000']
with tempfile.TemporaryDirectory(prefix='amigarom-export-') as directory:
    env = dict(os.environ, GIT_INDEX_FILE=str(Path(directory) / 'index'))
    git(source, 'read-tree', 'HEAD', env=env)
    git(source, 'add', '--', *paths, env=env)
    patch = subprocess.check_output(['git', '-C', str(source), 'diff', '--cached', '--binary', 'HEAD', '--', *paths], env=env)
    if not patch:
        raise RuntimeError('No native storage changes to export')
    (ROOT / 'patches/0002-native-storage.patch').write_bytes(patch)
    print(f'Recorded {len(patch)} bytes')
