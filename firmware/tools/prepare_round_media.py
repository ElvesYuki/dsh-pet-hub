"""Build the 54-action storage v2 image from fixed, private VP8 exports. No device I/O."""
import argparse
from pathlib import Path
from prepare_ota import seed_media, sha

ACTIONS = (0, 1, 2, 3, 4, 5, 6, 10, 11, 13, 17, 19, 20, 21, 25, 29, 31, 36, 37, 39,
           40, 41, 42, 43, 44, 48, 49, 51, 52, 54, 56, 57, 58, 59, 60, 62, 64, 67,
           69, 71, 74, 77, 78, 79, 80, 83, 85, 86, 87, 89, 90, 92, 93, 95)
MANIFESTS = (
    'b003a3ee07a9b2d244b1aa4e52ff9ace630213b87e8d94ef480ee93099dba093',
    'c2056dc3114dcfda7c667d327618cd4f6e9b3a17566889eaa08370985ea335f4',
    '9a85186c2d897882ea13b1ab0765f8db4dee8aa591452fd8331ee8e80233d033',
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('base', 'update', 'extra', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    for path, digest in zip((args.base, args.update, args.extra), MANIFESTS):
        if sha((path / 'manifest.json').read_bytes()).hex() != digest:
            raise ValueError('unexpected VP8 manifest')
    image, catalog, layout = seed_media(args.base, args.update, supplemental=args.extra,
                                        preload=ACTIONS, capacity=0x17b0000)
    if len(catalog) != 54 or layout['object_remaining_bytes'] != 916 * 1024:
        raise ValueError('storage v2 budget mismatch')
    with args.output.open('xb') as output:
        output.write(image)


if __name__ == '__main__':
    main()
