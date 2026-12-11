"""Validate and copy the locally compiled AROS banks, recording source/tool identity."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import hashlib
from rom_catalog import analyze
from aros_patches import validate

root = Path(__file__).resolve().parent.parent
source = Path(os.environ.get('AROS_SOURCE_DIR', '/home/jsopanen/.cache/amigarom/aros-source'))
build = Path(os.environ.get('AROS_BUILD_DIR', '/home/jsopanen/.cache/amigarom/aros-build'))
out = Path(os.environ.get('AROS_ARTIFACT_DIR', str(root / 'artifacts/prefs-r21')))
out.mkdir(parents=True, exist_ok=True)
revision = subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip()
if revision != '656d2825b63dce8e3acca5e139197864169dc209':
    raise RuntimeError('Unexpected source revision')
status = subprocess.check_output(['git', '-C', str(source), 'status', '--porcelain'], text=True)
patches = validate(source)
records = []
for name in ('aros-amiga-m68k-rom.bin', 'aros-amiga-m68k-ext.bin'):
    candidates = list((build / 'bin/amiga-m68k').rglob(name))
    if not candidates:
        raise RuntimeError('Missing built bank: ' + name)
    hashes = {analyze(p.read_bytes())['sha256'] for p in candidates}
    if len(hashes) != 1:
        raise RuntimeError('Ambiguous output banks: ' + str(candidates))
    data = candidates[0].read_bytes()
    info = analyze(data)
    assert info['size'] == 524288, info['size']
    assert info['checksum_valid'], info['checksum_sum']
    assert info['footer']['size_matches'] and info['footer']['standard_tail']
    (out / name).write_bytes(data)
    info['built_from'] = [str(p) for p in candidates]
    info['artifact'] = name
    records.append(info)
shutil.copyfile(source / 'LICENSE', out / 'AROS-LICENSE.txt')
names = {r['name'] for bank in records for r in bank['residents']}
assert 'cdfs-handler' in names and 'cdrom-handler' not in names, names
assert 'scsi_a4000t.device' in names, names
# The relocatable ROM link is rebuilt for every bank link; the RAM bootstrap
# map is a separate optional output and can be older than the ROM banks.
link_map = build / 'bin/amiga-m68k/gen/boot/aros-amiga-m68k-reloc.elf.map'
map_text = link_map.read_text()
assert 'cdfs_handler.ko' in map_text and 'cdrom_handler.ko' not in map_text
assert 'scsi_a4000t_device.ko' in map_text
shutil.copyfile(link_map, out / link_map.name)
notice = []
components = []
for path in sorted((source / 'rom/filesys/cdfs').glob('*')):
    if path.suffix not in ('.c', '.h'): continue
    data = path.read_bytes()
    header = data.split(b'*/', 1)[0] + b'*/\n'
    assert b'APL' in header and b'1.1' in header, path
    notice.append(str(path.relative_to(source)).encode() + b'\n' + header)
    components.append({'path':str(path.relative_to(source)), 'sha256':hashlib.sha256(data).hexdigest()})
(out / 'CDFS-NOTICE.txt').write_bytes(b'\n'.join(notice))
ncr_source=source/'arch/m68k-amiga/devs/scsi_a4000t'
ncr_files=[]
ncr_notices=[]
for path in sorted(ncr_source.iterdir()):
    data=path.read_bytes()
    ncr_files.append({'path':str(path.relative_to(source)),'sha256':hashlib.sha256(data).hexdigest()})
    if path.suffix in ('.c','.h'):
        header=data.split(b'*/',1)[0]+b'*/\n'
        assert b'AROS Public License 1.1' in header
        ncr_notices.append(str(path.relative_to(source)).encode()+b'\n'+header)
(out/'NCR-NOTICE.txt').write_bytes(b'\n'.join(ncr_notices))
manifest = {'source_repository': 'https://github.com/aros-development-team/AROS.git',
            'source_revision': revision, 'source_status': 'patched' if status else 'clean',
            'local_patches': [{'path': str(p.relative_to(root)), 'sha256': hashlib.sha256(p.read_bytes()).hexdigest()} for p in patches],
            'submodule_status': subprocess.check_output(['git', '-C', str(source), 'submodule', 'status', '--recursive'], text=True).splitlines(),
            'configure_arguments': ['--target=amiga-m68k', '--with-cpu=68000', '--with-serial-debug'],
            'compiler': subprocess.check_output([str(build / 'bin/linux-x86_64/tools/crosstools/m68k-aros-gcc'), '--version'], text=True).splitlines()[0],
            'emulator': subprocess.check_output(['fs-uae', '--version'], text=True).strip(),
            'banks': records,
            'scope': 'Two-bank emulator AROS ROM. Source status and any local patch are explicit. Not a stock 512 KiB drop-in image.',
            'cd_filesystem': {'name':'AROS CDFS / ISO9660','license':'APL 1.1', 'notice':'CDFS-NOTICE.txt',
                'source_files':components,'linked_resident':'cdfs-handler','excluded_handler':'cdrom-handler',
                'link_map':link_map.name,'link_map_sha256':hashlib.sha256(link_map.read_bytes()).hexdigest()},
            'native_a4000t_scsi': {'driver':'scsi_a4000t.device','license':'APL 1.1','notice':'NCR-NOTICE.txt',
                'source_files':ncr_files,'controller':'NCR53C710 at DD0040','scope':'Narrow asynchronous SCSI, targets 0-6, LUN 0, 512-byte sectors, 32-bit byte offsets; single-command DMA with worker/ISR completion and VBlank deadline.'},
            'storage_recovery': {'drivers':['scsi_a3000.device','scsi_a4000t.device'],
                'flush':'CMD_UPDATE issues whole-medium SYNCHRONIZE CACHE(10), IMMED=0; errors are propagated.',
                'retry':'At most three attempts for Unit Attention or becoming-ready sense; transport failures reset the controller without automatic command replay.',
                'cancellation':'FIFO worker; queued removal and active cancellation wakeup; worker halts DMA before reply.',
                'completion':'PORTS ISR and sleeping worker; per-unit read/write/flush millisecond deadlines rounded up using Exec VBlankFrequency; initialization/reset retain bounded polling.',
                'deadline_api':'tools/native_scsi_deadlines.h: version 1 private GET/SET commands, 20..120000 ms, zero resets to 2000 ms; settings apply to each subsequent hardware command/attempt.',
                'deadline_header_sha256':hashlib.sha256((source/'arch/m68k-amiga/devs/native_scsi_deadlines.h').read_bytes()).hexdigest(),
                'queue_source_sha256':hashlib.sha256((source/'arch/m68k-amiga/devs/native_storage_queue.h').read_bytes()).hexdigest(),
                'limits':'Physical drive recovery, electrical timing and real DMA coherency remain unvalidated.'},
            'warm_reset': {'source':'arch/m68k-amiga/exec/coldreboot.c',
                'sha256':hashlib.sha256((source/'arch/m68k-amiga/exec/coldreboot.c').read_bytes()).hexdigest(),
                'scope':'Detected 030/040 MMU reset stubs restore physical probing state before ROM restart; no-MMU reset path retained. Identity-mapped ROM layouts only validated.'},
            'licensing_limit': 'CDVDFS is excluded from these ROM banks. Its non-commercial notice does not apply to the replacement CDFS, whose source headers specify APL 1.1. Other upstream components retain their own notices; this is not a claim that every component has one license.',
            'reproducibility_limit': 'Build embeds dates; pinned sources do not by themselves guarantee byte-identical rebuilds.'}
(out / 'build-manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
print(json.dumps([{k: i[k] for k in ('artifact', 'sha256', 'size', 'checksum_valid', 'resident_count')} for i in records], indent=2))
