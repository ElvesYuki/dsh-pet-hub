"""Build pet_resources from the verified 54-action seed and independent static files."""
import argparse
from pathlib import Path
import struct

from prepare_ota import ROOT, SECTOR, STAGING, sha

MAX_OBJECTS = 512
SIZE = 24 * 1024 * 1024
SEED = '51a696632c0cd62ee91b7b185ded5e621022f6364f236f3d4d22dee6fd33ff80'
TYPES = ('music', 'sound', 'image', 'icon', 'font', 'theme', 'data')
RECORD = struct.Struct('<6I32s')


def resource(kind, number, version, path):
    if kind not in TYPES or not 0 <= number < 65535 or not 0 < version < 2**32:
        raise ValueError('bad type, id or version')
    with path.open('rb') as f:
        data = f.read(STAGING - SECTOR + 1)
    if not 0 < len(data) <= STAGING - SECTOR:
        raise ValueError('invalid object size')
    if kind == 'music' and (len(data) % 67 or max(data[2::67]) > 88):
        raise ValueError('invalid IMA block')
    return TYPES.index(kind) + 1, number, version, data


def pack(seed, resources):
    # This exact digest pins the layout, provenance and payloads of all 54 animations.
    if sha(seed).hex() != SEED:
        raise ValueError('expected verified round storage v2 seed')
    image = bytearray(seed)
    image.extend(b'\xff' * (SIZE - len(image)))
    count = struct.unpack_from('<I', image, 12)[0]
    directory = bytearray(32 + MAX_OBJECTS * RECORD.size)
    end = 32 + count * RECORD.size
    directory[:end] = image[:end]
    position = 2 * ROOT
    for index in range(count):
        _, _, _, offset, size, _, _ = RECORD.unpack_from(directory, 32 + index * RECORD.size)
        position = max(position, offset + SECTOR + (size + SECTOR - 1) // SECTOR * SECTOR)
    seen = set()
    for tag, number, version, data in resources:
        if (tag, number) in seen or count >= MAX_OBJECTS:
            raise ValueError('duplicate key or full directory')
        seen.add((tag, number))
        end = position + SECTOR + (len(data) + SECTOR - 1) // SECTOR * SECTOR
        if end > SIZE - STAGING:
            raise ValueError('not enough space after staging reserve')
        digest = sha(data)
        RECORD.pack_into(directory, 32 + count * RECORD.size, 0x10000 + tag, number, version,
                         position, len(data), 0, digest)
        struct.pack_into('<8s4I32s8x', image, position, b'RPRESOB1', number, len(data), tag, version, digest)
        image[position + SECTOR:position + SECTOR + len(data)] = data
        count += 1
        position = end
    struct.pack_into('<8sII', directory, 0, b'RPRESRT2', 1, count)
    root = directory + sha(directory) + image[len(directory) + 32:ROOT]
    image[:2 * ROOT] = root * 2
    return image, count, SIZE - STAGING - position


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('seed', 'music_dir', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--add', action='append', nargs=4, metavar=('TYPE', 'ID', 'VERSION', 'FILE'), default=[])
    args = parser.parse_args()
    files = [resource('music', i, 1, args.music_dir / name)
             for i, name in enumerate(('grove.ima', 'breeze.ima'))]
    files.extend(resource(k, int(n), int(v), Path(p)) for k, n, v, p in args.add)
    image, count, free = pack(args.seed.read_bytes(), files)
    with args.output.open('xb') as out:
        out.write(image)
    print(f'{count} objects, {free // 1024} KiB free, SHA-256 {sha(image).hex()}')


if __name__ == '__main__':
    main()
