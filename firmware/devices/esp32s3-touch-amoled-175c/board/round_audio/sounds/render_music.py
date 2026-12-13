"""Render the two original scores to independently seekable mono IMA blocks."""
import math
import struct
import sys
from pathlib import Path

RATE = 16000
BLOCK = 128
STEPS = (
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,
    73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,
    449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,
    2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,
    7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,
    24623,27086,29794,32767)
INDEX = (-1,-1,-1,-1,2,4,6,8)


def encode(pcm):
    out = bytearray()
    index = 0
    for at in range(0, len(pcm), BLOCK):
        block = pcm[at:at + BLOCK]
        block += [0] * (BLOCK - len(block))
        predicted = block[0]
        out.extend(struct.pack('<hB', predicted, index))
        codes = []
        for sample in block[1:]:
            error = sample - predicted
            step = STEPS[index]
            code = 8 if error < 0 else 0
            error = abs(error)
            delta = step >> 3
            for mask, unit in ((4, step), (2, step >> 1), (1, step >> 2)):
                if error >= unit:
                    code |= mask
                    error -= unit
                    delta += unit
            predicted = max(-32768, min(32767, predicted + (-delta if code & 8 else delta)))
            index = max(0, min(88, index + INDEX[code & 7]))
            codes.append(code)
        codes.append(0)
        out.extend(low | high << 4 for low, high in zip(codes[::2], codes[1::2]))
    return out


def render(beat, melody, bass, bright):
    samples = [0.] * int(RATE * (16 * beat + .65))

    def pluck(at, note, strength, decay):
        start = round(at * RATE)
        freq = 440 * 2 ** ((note - 69) / 12)
        for i in range(min(int(1.3 * RATE), len(samples) - start)):
            t = i / RATE
            phase = math.tau * freq * t
            fundamental = math.sin(phase) * math.exp(-decay * t)
            partials = (.30 * math.sin(phase * 2) + bright * math.sin(phase * 3.002)) * math.exp(-11 * t)
            samples[start + i] += strength * min(1, i / 85) * (fundamental + partials)

    for i, note in enumerate(melody):
        if note:
            pluck(i * beat / 2, note, .46 if i % 4 == 0 else .36, 4.8)
    for i, root in enumerate(bass):
        pluck(i * 2 * beat, root, .27, 4)
        pluck((i * 2 + 1) * beat, root + 7, .18, 5)
    return [round(21500 * v * min(1, (len(samples) - i - 1) / 900)) for i, v in enumerate(samples)]


if __name__ == '__main__':
    dest = Path(sys.argv[1])
    dest.mkdir(exist_ok=True, parents=True)
    def write_track(name, pcm):
        (dest / (name + '.ima')).write_bytes(encode(pcm))
        if sys.argv[2:] == ['--pcm']:
            padded = pcm + [0] * (-len(pcm) % BLOCK)
            (dest / (name + '.pcm')).write_bytes(struct.pack(f'<{len(padded)}h', *padded))

    write_track('grove', render(.48,
        [64,67,69,0,71,69,67,64,62,66,69,0,67,66,62,0,
         64,67,72,71,69,0,67,64,62,67,66,62,64,0,60,0],
        [48,45,50,55,48,53,50,48], .19))
    write_track('breeze', render(.55,
        [69,0,76,74,72,0,69,67,65,69,72,0,71,67,64,0,
         69,72,76,0,77,76,72,69,67,71,74,71,72,0,69,0],
        [45,48,53,52,45,53,55,45], .08))
    if len(sys.argv) == 3 and sys.argv[2] == '--partition':
        import hashlib
        first = (dest / 'grove.ima').read_bytes()
        second = (dest / 'breeze.ima').read_bytes()
        tracks = first + second
        if not first or not second or len(first) % 67 or len(second) % 67 or len(tracks) > 160 * 1024:
            raise ValueError('unexpected IMA track sizes')
        (dest / 'pet_audio.bin').write_bytes(tracks.ljust(160 * 1024, b'\xff') * 2)
        digest = ','.join(map(str, hashlib.sha256(tracks).digest()))
        (dest / 'music_layout.h').write_text(
            f'#pragma once\nconstexpr unsigned grove_bytes = {len(first)}, song_bytes = {len(tracks)};\n'
            f'constexpr uint8_t song_digest[] = {{{digest}}};\n')
