"""Reconstruct all frames from generated rectangles and compare all three planes."""
import hashlib
import pathlib
import re
import struct
import subprocess
import sys

image = pathlib.Path(sys.argv[1]).read_bytes()
header = pathlib.Path(sys.argv[2]).read_text()
total = count = area = 0
for digest, frames, offset in re.findall(r'\{\{([\d,]+)\},(\d+),region_(\d+)\}', header):
    count += 1
    pos = int(offset)
    size = struct.unpack_from('<I', image, pos + 12)[0]
    data = image[pos + 4096:pos + 4096 + size]
    assert hashlib.sha256(data).digest() == bytes(map(int, digest.split(',')))
    entries = header.split('region_' + offset + ' [] = {')[1].split('};')[0]
    boxes = re.findall(r'\{([\d,]+)\}', entries)
    assert len(boxes) == int(frames) and boxes[0] == '0,0,20,20'
    raw = subprocess.check_output(['ffmpeg', '-v', 'error', '-xerror', '-f', 'ivf',
                                   '-i', 'pipe:0', '-fps_mode', 'passthrough',
                                   '-pix_fmt', 'yuv420p', '-f', 'rawvideo', 'pipe:1'], input=data)
    assert len(raw) == len(boxes) * 240000
    screen = bytearray(240000)
    for i, box in enumerate(boxes):
        x, y, r, b = map(int, box.split(','))
        assert 0 <= x < r <= 20 and 0 <= y < b <= 20
        total += 1
        area += (20*(r-x)+2) * (20*(b-y)+2)
        frame = memoryview(raw)[i*240000:(i+1)*240000]
        for start, side in ((0, 400), (160000, 200), (200000, 200)):
            step = side // 20
            for row in range(y*step, b*step):
                base = start + side * row
                region = slice(base + x*step, base + r*step)
                screen[region] = frame[region]
        assert screen == frame, (pos, i)
assert count
print(count, total, round(area/(total*402*402), 5))
