"""Create original mixed-mode CUE discs with distinct data and stereo test tones."""
from pathlib import Path
import hashlib
import json
import math
import struct
import subprocess
import wave
import argparse

root = Path(__file__).resolve().parent.parent
cache = Path('/home/jsopanen/.cache/amigarom')
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=cache/'audio-media-v3')
parser.add_argument('--swap-stress', action='store_true', help='Boot the active-playback and open-file swap test')
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(parents=True,exist_ok=False)
tools = cache / 'aros-build/bin/linux-x86_64/tools'
source = 'guest_cd_swap.c' if args.swap_stress else 'guest_cd_audio.c'
subprocess.run([str(tools / 'crosstools/m68k-aros-gcc'), '-Os', '-m68000', '-msoft-float', '-static',
                str(root / 'tools' / source), '-o', str(out / 'guest.elf')], check=True)
for suffix, frequencies in [('A', (440,880)), ('B',(660,1320))]:
    disc = out / suffix
    (disc / 'C').mkdir(parents=True, exist_ok=True)
    (disc / 'S').mkdir(exist_ok=True)
    subprocess.run([str(tools / 'elf2hunk'), str(out / 'guest.elf'), str(disc / 'C/GuestCDAudio')], check=True)
    (disc / 'S/Startup-Sequence').write_text('Stack 32768\nC:GuestCDAudio\n')
    (disc / 'disc-id.txt').write_text(suffix + '\n')
    iso = out / f'disc-{suffix}.iso'
    subprocess.run(['genisoimage','-quiet','-R','-iso-level','2','-V',f'AROS_AUDIO_{suffix}','-o',str(iso),str(disc)],check=True)
    tone = out / f'tone-{suffix}.wav'
    with wave.open(str(tone),'wb') as wav:
        wav.setparams((2,2,44100,0,'NONE','not compressed'))
        wav.writeframes(b''.join(struct.pack('<hh',*[int(10000 * math.sin(2*math.pi*f*i/44100)) for f in frequencies]) for i in range(44100*12)))
    cue = out / f'disc-{suffix}.cue'
    cue.write_text(f'FILE "{iso.name}" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\nFILE "{tone.name}" WAVE\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n')
records = [{'file':str(p), 'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in sorted(out.glob('disc-*'))+sorted(out.glob('tone-*'))]
manifest = out / 'media.json' if args.swap_stress else root / 'analysis/audio-media.json'
manifest.write_text(json.dumps(records,indent=2))
print(json.dumps(records,indent=2))
