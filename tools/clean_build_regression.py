"""Clean-build regression and release verification runner for Universal Kickstart."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
PINNED_REVISION = '656d2825b63dce8e3acca5e139197864169dc209'
FAULT_RE = re.compile(r'^(?:Exception 3|CPU halted|Software Failure|Bus Error).*$', re.M | re.I)


def check_emulator_faults(run_dir: Path) -> list[str]:
    faults = []
    for log_name in ('emulator-stdout.log', 'emulator.log'):
        p = run_dir / log_name
        if not p.exists():
            continue
        text = p.read_text(errors='replace')
        for m in FAULT_RE.finditer(text):
            faults.append(m.group(0))
        # Ignore AROS's intentional boot-time CPU probe (trap handler at 00F803A6).
        for line in text.splitlines():
            if 'Illegal instruction:' in line and '-> 00F803A6' not in line:
                faults.append(line)
    return faults


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', type=Path, default=ROOT / 'artifacts/universal-kickstart-r6')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--profiles', nargs='+', default=['a500-stock', 'a500plus-stock', 'a1200', 'a4000-mmu', 'a4000-060'])
    parser.add_argument('--seconds', type=int, default=35)
    parser.add_argument('--verify-clean-source', type=Path, default=None,
                        help='Optional AROS source checkout to validate against PINNED_REVISION and patches/')
    args = parser.parse_args()

    if args.verify_clean_source:
        rev = subprocess.check_output(['git', '-c', 'safe.directory=*', '-C', str(args.verify_clean_source), 'rev-parse', 'HEAD'], text=True).strip()
        if rev != PINNED_REVISION:
            raise RuntimeError(f'Unexpected AROS revision {rev} != {PINNED_REVISION}')
        subprocess.run([sys.executable, str(ROOT / 'tools/aros_patches.py'), str(args.verify_clean_source)],
                       env=os.environ | {'GIT_CONFIG_PARAMETERS': "'safe.directory=*'"}, check=True)

    pkg = args.package.resolve()
    rom = pkg / 'aros-universal-kickstart.rom'
    if not rom.exists():
        raise FileNotFoundError(rom)

    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    summary = {'package': str(pkg), 'rom_sha256': hashlib.sha256(rom.read_bytes()).hexdigest(), 'runs': {}}
    failed = 0
    for profile in args.profiles:
        run_dir = out / profile
        cmd = [
            'bash', str(ROOT / 'tools/run_emulator_wsl.sh'), profile,
            '--rom', str(rom),
            '--disk', str(ROOT / 'artifacts/test-disk'),
            '--output', str(run_dir),
            '--seconds', str(args.seconds),
        ]
        cp = subprocess.run(cmd, capture_output=True, text=True)
        rj = run_dir / 'run.json'
        data = json.loads(rj.read_text(encoding='utf-8')) if rj.exists() else {}
        faults = check_emulator_faults(run_dir)
        passed = (
            cp.returncode == 0
            and data.get('exit_code') == 0
            and data.get('explicit_rom_load_verified') is True
            and data.get('guest_smoke_pass') is True
            and data.get('cpu_accel_pass') is True
            and not faults
        )
        if not passed:
            failed += 1
        summary['runs'][profile] = {
            'passed': passed,
            'exit_code': data.get('exit_code'),
            'rom_verified': data.get('explicit_rom_load_verified'),
            'smoke_pass': data.get('guest_smoke_pass'),
            'cpu_accel_pass': data.get('cpu_accel_pass'),
            'actual_memory_banks': data.get('actual_memory_banks', []),
            'faults': faults,
        }
    (out / 'regression-summary.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'failed': failed, 'total': len(args.profiles)}, indent=2))
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
