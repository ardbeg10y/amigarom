"""Build host-native modules and run all bounded supplied-binary comparisons.

Linux/WSL validation helper; requires machine68k==0.5.1 in this Python environment.
Explicit caller-supplied game files stay local. Does not build the AROS target.
"""
import argparse
import hashlib
import importlib.metadata
import json
import subprocess
import sys
from pathlib import Path


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk', type=Path)
    parser.add_argument('game_data', type=Path)
    parser.add_argument('--build-dir', required=True, type=Path)
    parser.add_argument('--output-dir', required=True, type=Path)
    parser.add_argument('--cc', default='cc')
    args = parser.parse_args()
    if importlib.metadata.version('machine68k') != '0.5.1':
        parser.error('these recorded comparisons require machine68k==0.5.1')
    root = Path(__file__).resolve().parent.parent
    args.build_dir.mkdir(parents=True, exist_ok=True)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    compiler = subprocess.run([args.cc, '--version'], check=True, capture_output=True, text=True).stdout.splitlines()[0]
    reports = {}
    library = args.build_dir/'libscr_native.so'
    sources = sorted(path for path in (root/'src').glob('scr_*.c') if not path.name.startswith('scr_aros'))
    subprocess.run([args.cc, '-std=c11', '-O2', '-fPIC', '-shared', '-Wall', '-Wextra',
                    '-Wpedantic', '-Wconversion', '-Werror', '-Wl,-z,defs',
                    *map(str,sources), '-o', str(library)], check=True)
    modules = ('physics','input','render','audio','track','contact','controls','scene','dynamics','simulation','loop','bridge','flow','hud','race','overlay','damage',
               'mountains','visibility','segmentview','farview','trackdraw','opponentdraw','background','sourceframe')
    for module in modules:
        output = args.output_dir / f'stuntcarracer-{module}-cpu-comparison.json'
        command = [sys.executable, str(root/'tests'/f'compare_68k_{module}.py'),
                   str(args.hunk), str(args.game_data), str(library), '--output', str(output)]
        if module not in ('track','controls','loop','scene'):
            cases = 5000 if module=='audio' else 4000 if module in ('bridge','flow') else 2000 if module in ('race','opponentdraw') else 150 if module=='visibility' else 256 if module=='sourceframe' else 1000
            command += ['--cases',str(cases)]
        if module == 'physics':
            command += ['--trig']
        if module == 'opponentdraw':
            command += ['--integrated']
        subprocess.run(command, check=True)
        reports[module] = json.loads(output.read_text())
    paths = sorted(root.glob('src/*.[ch]')) + sorted(root.glob('tests/*.py'))
    result = {
        'compiler': compiler,
        'machine68k': importlib.metadata.version('machine68k'),
        'hunk_sha256': sha(args.hunk), 'game_data_sha256': sha(args.game_data),
        'source_sha256': {str(path.relative_to(root)): sha(path) for path in paths},
        'native_library_sha256': sha(library),
        'native_compiled_sources': [str(path.relative_to(root)) for path in sources],
        'comparisons': {name: report.get('total_cases', report.get('total_cpu_invocations'))
                        for name, report in reports.items()},
        'native_target': 'host shared libraries only; not AROS PPC64',
        'scope': 'bounded routine/segment comparisons; no complete-game trace or target runtime',
    }
    result['total_comparisons'] = sum(result['comparisons'].values())
    (args.output_dir/'stuntcarracer-native-validation.json').write_text(json.dumps(result, indent=2)+'\n')
    print(f"PASS {result['total_comparisons']} bounded original-CPU/native comparisons")


if __name__ == '__main__':
    main()
