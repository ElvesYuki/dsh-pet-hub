"""Generate digest-bound tile limits from a local 24 MiB resource image."""
import hashlib
import pathlib
import struct
import subprocess
import sys


def bounds(prev, cur):
    if prev is None:
        return (0, 0, 20, 20)
    left = top = 20
    right = bottom = 0
    for base, stride in ((0, 400), (160000, 200), (200000, 200)):
        tile = stride // 20
        for y in range(stride):
            start = base + stride * y
            a, b = prev[start:start + stride], cur[start:start + stride]
            if a == b:
                continue
            top = min(top, y // tile)
            bottom = max(bottom, y // tile + 1)
            for x in range(left):
                if a[x*tile:(x+1)*tile] != b[x*tile:(x+1)*tile]:
                    left = x
                    break
            for x in range(19, right - 1, -1):
                if a[x*tile:(x+1)*tile] != b[x*tile:(x+1)*tile]:
                    right = x + 1
                    break
    return (left, top, right, bottom) if right else (0, 0, 20, 20)


def generate(image):
    if len(image) != 24 * 1024 * 1024:
        raise ValueError("expected 24 MiB resource image")
    maps = []
    for pos in range(131072, len(image), 4096):
        if image[pos:pos + 8] != b'RPVP8IV1':
            continue
        size, count = struct.unpack_from('<II', image, pos + 12)
        data = image[pos + 4096:pos + 4096 + size]
        if not (32 < size <= 520192 and 2 <= count <= 1450 and len(data) == size
                and data[:12] == b'DKIF\0\0 \0VP80'
                and struct.unpack_from('<HHIII', data, 12) == (400, 400, 24, 1, count)):
            raise ValueError("unexpected IVF profile")
        digest = hashlib.sha256(data).digest()
        raw = subprocess.check_output(['ffmpeg', '-v', 'error', '-xerror', '-f', 'ivf',
                                       '-i', 'pipe:0', '-fps_mode', 'passthrough',
                                       '-pix_fmt', 'yuv420p', '-f', 'rawvideo', 'pipe:1'], input=data)
        if len(raw) != count * 240000:
            raise ValueError("frame count mismatch")
        name = f'region_{pos}'
        print('constexpr vp8_daily::TileBounds', name, '[] = {')
        prev = None
        for i in range(count):
            cur = raw[240000*i:240000*(i+1)]
            print('{' + ','.join(map(str, bounds(prev, cur))) + '},')
            prev = cur
        print('};')
        maps.append((','.join(map(str, digest)), count, name))
    if not maps:
        raise ValueError("no animations")
    print('constexpr vp8_daily::RegionMap region_maps[] = {')
    for digest, count, name in maps:
        print('{{' + digest + '},' + str(count) + ',' + name + '},')
    print('};')


if __name__ == '__main__':
    generate(pathlib.Path(sys.argv[1]).read_bytes())
