"""Apply or verify the exact recorded patch series without changing Git's index."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent

def patch_paths():
    return sorted((ROOT / 'patches').glob('[0-9][0-9][0-9][0-9]-*.patch'))

def git(source, *args, env=None):
    return subprocess.check_output(['git', '-C', str(source), *args], env=env, text=True).strip()

def validate(source, apply=False, patches=None):
    with tempfile.TemporaryDirectory(prefix='amigarom-index-') as directory:
        env = dict(os.environ, GIT_INDEX_FILE=str(Path(directory) / 'index'))
        head = git(source, 'rev-parse', 'HEAD^{tree}')
        git(source, 'read-tree', 'HEAD', env=env)
        git(source, 'add', '-A', '--', '.', env=env)
        actual = git(source, 'write-tree', env=env)
        git(source, 'read-tree', 'HEAD', env=env)
        trees = [head]
        patches = patch_paths() if patches is None else patches
        for patch in patches:
            git(source, 'apply', '--cached', str(patch), env=env)
            trees.append(git(source, 'write-tree', env=env))
        if actual == trees[-1]:
            return patches
        if apply and actual in trees:
            for patch in patches[trees.index(actual):]:
                git(source, 'apply', str(patch))
            return validate(source, patches=patches)
        raise RuntimeError('AROS source differs from the recorded patch series; existing changes were preserved.')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--apply', action='store_true')
    parser.add_argument('--patch',type=Path,action='append',help='Use an explicit patch series, e.g. emulator patches')
    args = parser.parse_args()
    print('\n'.join(str(p.relative_to(ROOT)) for p in validate(args.source, args.apply, args.patch)))
