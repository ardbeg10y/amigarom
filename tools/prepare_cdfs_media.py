"""Build fresh ISO9660 and Rock Ridge fixtures for the open CDFS regression."""
from pathlib import Path
import argparse
import subprocess
import hashlib
import json
ROOT=Path(__file__).resolve().parent.parent
CACHE=Path('/home/jsopanen/.cache/amigarom')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=CACHE/'cdfs-media')
out=parser.parse_args().output.resolve()
out.mkdir(parents=True,exist_ok=False)
tools=CACHE/'aros-build/bin/linux-x86_64/tools'
disc=out/'disc'
(disc/'C').mkdir(parents=True)
(disc/'S').mkdir()
subprocess.run([str(tools/'crosstools/m68k-aros-gcc'),'-Os','-m68000','-msoft-float','-static',str(ROOT/'tools/guest_cdfs.c'),'-o',str(out/'guest.elf')],check=True)
subprocess.run([str(tools/'elf2hunk'),str(out/'guest.elf'),str(disc/'C/GuestCDFS')],check=True)
(disc/'S/Startup-Sequence').write_text('Stack 32768\nC:GuestCDFS\n')
(disc/'payload.bin').write_bytes(bytes(((i*13)^0x5a)&255 for i in range(65537)))
(disc/'empty').write_bytes(b'')
(disc/'Directory With Spaces').mkdir()
(disc/'Directory With Spaces/Mixed Case Long Filename.txt').write_text('Rock Ridge works\n')
image=out/'cdfs.iso'
subprocess.run(['genisoimage','-quiet','-R','-iso-level','2','-V','AROS_OPEN_CDFS','-o',str(image),str(disc)],check=True)
record={'image':str(image),'sha256':hashlib.sha256(image.read_bytes()).hexdigest(),'source_sha256':hashlib.sha256((ROOT/'tools/guest_cdfs.c').read_bytes()).hexdigest()}
(ROOT/'analysis/cdfs-media.json').write_text(json.dumps(record,indent=2))
print(json.dumps(record,indent=2))
