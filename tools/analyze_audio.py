"""Measure captured CD stereo tones and pause silence without audio-device access."""
from pathlib import Path
import argparse
import array
import hashlib
import json
import math
import sys
import wave

def amplitude(samples, frequency, rate):
    coefficient = 2 * math.cos(2 * math.pi * frequency / rate)
    first = second = 0.0
    for value in samples:
        current = value + coefficient * first - second
        second, first = first, current
    return 2 * math.sqrt(max(0, first*first + second*second - coefficient*first*second)) / len(samples)

def analyze(directory):
    source = directory / 'audio.wav'
    with wave.open(str(source)) as wav:
        assert wav.getnchannels() == 2 and wav.getsampwidth() == 2
        rate = wav.getframerate()
        samples = array.array('h', wav.readframes(wav.getnframes()))
    if sys.byteorder != 'little': samples.byteswap()
    frequencies = (440, 880, 660, 1320)
    size = rate // 4
    windows = []
    for start in range(0, len(samples)//2 - size + 1, size):
        channels = [samples[2*start+c:2*(start+size):2] for c in (0,1)]
        window = {'seconds':start/rate,
                  'rms':[math.sqrt(sum(v*v for v in channel)/size) for channel in channels],
                  'amplitudes':[{str(f):round(amplitude(channel,f,rate),2) for f in frequencies} for channel in channels]}
        windows.append(window)
    def tone(window, left, right):
        l,r = window['amplitudes']
        return l[str(left)] > 500 and r[str(right)] > 500 and l[str(left)] > 2*l[str(right)] and r[str(right)] > 2*r[str(left)]
    a = [w['seconds'] for w in windows if tone(w,440,880)]
    b = [w['seconds'] for w in windows if tone(w,660,1320)]
    run = json.loads((directory / 'run.json').read_text())
    duration = len(samples)/2/rate
    # Wave capture begins after emulator launch. Align the clocks by their
    # common shutdown; trim 0.6 s at each boundary to exclude output buffering.
    offset = run['duration_seconds'] - duration
    events = {e['line']:e['seconds'] for e in run.get('serial_events',[])}
    pause = events.get('AUDIO_STAGE pause')
    resume = events.get('AUDIO_STAGE resume')
    silent_pause = None
    if pause is not None and resume is not None:
        middle = [w for w in windows if pause-offset+0.6 <= w['seconds'] <= resume-offset-0.6]
        silent_pause = bool(middle) and max(max(w['rms']) for w in middle) < 100
    result = {'capture_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
              'rate':rate,'channels':2,'duration_seconds':duration,
              'audio_clock_offset_estimate':offset,
              'disc_A_stereo_tone_windows':a,'disc_B_stereo_tone_windows':b,
              'disc_A_stereo_verified':len(a)>=4, 'disc_B_stereo_verified':len(b)>=4,
              'pause_silence_verified':silent_pause,'windows':windows}
    (directory / 'audio-analysis.json').write_text(json.dumps(result,indent=2))
    print(json.dumps({k:v for k,v in result.items() if k!='windows'},indent=2))
    return result

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    analyze(parser.parse_args().directory)
