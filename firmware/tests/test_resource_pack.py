"""Exercise the Python writer and firmware reader on a private, immutable animation seed."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from prepare_resources import TYPES, pack, resource


def reject(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError('invalid resource accepted')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('seed', 'music_dir', 'reader'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    seed = args.seed.read_bytes()
    files = [resource('music', i, 1, args.music_dir / name)
             for i, name in enumerate(('grove.ima', 'breeze.ima'))]
    reject(pack, seed[:-1], files)
    reject(pack, seed, files + files)
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / 'sample'
        source.write_bytes(b'')
        reject(resource, 'data', 0, 1, source)
        source.write_bytes(bytes([0, 0, 89]) + bytes(64))
        reject(resource, 'music', 0, 1, source)
        reject(resource, 'unknown', 0, 1, source)
        source.write_bytes(bytes(520193))
        reject(resource, 'image', 0, 1, source)
        source.write_bytes(bytes(520192))
        reject(pack, seed, files + [resource('data', i, 1, source) for i in range(3)])
        for tag, kind in enumerate(TYPES[1:], 2):
            source.write_bytes(bytes([tag]))
            files.append(resource(kind, 0, 1, source))
        image, count, free = pack(seed, files)
        assert count == 62 and free == 1028 * 1024
        path = Path(folder) / 'test.bin'
        path.write_bytes(image)
        subprocess.run([args.reader.resolve(), path, '--mixed'], check=True)


if __name__ == '__main__':
    main()
