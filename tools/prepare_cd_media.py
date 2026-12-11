"""Compile a read-only optical guest workload and make a native ISO image."""
from pathlib import Path
import subprocess
import json
import hashlib

root = Path(__file__).resolve().parent.parent
cache = Path('/home/jsopanen/.cache/amigarom')
build = cache / 'aros-build/bin/linux-x86_64/tools'
disk = cache / 'cd-disk'
(disk / 'C').mkdir(parents=True, exist_ok=True)
(disk / 'S').mkdir(exist_ok=True)
source = (root / 'tools/guest_smoke.c').read_text()
source = source.replace('SYS:smoke-results.txt', 'RAM:smoke-results.txt').replace('SYS:guest-io.tmp', 'RAM:guest-io.tmp')
marker = '    FPuts(log_file, failures ?'
assert source.count(marker) == 1
source = source.replace(marker, '''    file = Open("SYS:payload.bin", MODE_OLDFILE);
    okay = file != 0;
    if (file) {
        int block;
        for (block = 0; block < 256; block++) {
            if (Read(file, input, 256) != 256) { okay = 0; break; }
            for (i = 0; i < 256; i++) if (input[i] != (UBYTE)(i ^ 0x5a)) okay = 0;
        }
        Close(file);
    }
    check(okay, "native optical 64KiB payload read/compare");
''' + marker)
source = source.replace('    return failures ? 20 : 0;', '''    file = Open("RAM:smoke-results.txt", MODE_OLDFILE);
    if (file) {
        LONG ch;
        while ((ch = FGetC(file)) != -1) RawPutChar((UBYTE)ch);
        Close(file);
    }
    return failures ? 20 : 0;''')
test_source = root / 'tools/guest_cd_smoke.c'
test_source.write_text(source)
subprocess.run([str(build / 'crosstools/m68k-aros-gcc'), '-Os', '-m68000', '-msoft-float', '-static', str(test_source), '-o', str(cache / 'cd-smoke.elf')], check=True)
subprocess.run([str(build / 'elf2hunk'), str(cache / 'cd-smoke.elf'), str(disk / 'C/GuestCDSmoke')], check=True)
(disk / 'S/Startup-Sequence').write_text('Stack 32768\nC:GuestCDSmoke\n')
(disk / 'payload.bin').write_bytes(bytes(i ^ 0x5a for i in range(256)) * 256)
iso = cache / 'native-cd.iso'
subprocess.run(['genisoimage', '-quiet', '-iso-level', '2', '-R', '-V', 'AROS_CD_TEST', '-o', str(iso), str(disk)], check=True)
print(json.dumps({'image': str(iso), 'sha256': hashlib.sha256(iso.read_bytes()).hexdigest(), 'guest_executable_sha256': hashlib.sha256((disk / 'C/GuestCDSmoke').read_bytes()).hexdigest()}, indent=2))
