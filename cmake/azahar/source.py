# SPDX-License-Identifier: GPL-3.0-only
"""Stream only selected files from the hash-verified upstream archive."""
from pathlib import Path, PurePosixPath
import re
import shutil
import sys
import tarfile


def prepare(archive, destination, includes, excludes):
    root = Path(destination).resolve(strict=True)
    allow = re.compile(includes, re.I)
    reject = re.compile(excludes, re.I)
    names = []
    with tarfile.open(archive, 'r|xz') as source:
        for item in source:
            if not allow.match(item.name) or reject.search(item.name):
                continue
            path = PurePosixPath(item.name)
            if not item.isfile() or '..' in path.parts or '\\' in item.name or ':' in item.name:
                raise ValueError('Unexpected upstream entry: ' + item.name)
            target = root.joinpath(*path.parts[1:])
            target.parent.mkdir(parents=True, exist_ok=True)
            with source.extractfile(item) as stream, target.open('xb') as out:
                shutil.copyfileobj(stream, out, 1024 * 1024)
            names.append(item.name)
    if len(names) != 9302:
        raise ValueError(f'Unexpected source inventory: {len(names)} files')
    (root.parent / 'inputs.txt').write_text('\n'.join(names) + '\n', encoding='utf-8')


def pack():
    with tarfile.open('source.tar.gz', 'x:gz', compresslevel=4) as bundle:
        for name in Path('sources.txt').read_text(encoding='utf-8').splitlines():
            if not Path(name).is_file() or Path(name).is_symlink():
                raise ValueError('Invalid source: ' + name)
            bundle.add(name, arcname=name, recursive=False)


if __name__ == '__main__':
    if sys.argv[1:] == ['pack']:
        pack()
    else:
        prepare(*sys.argv[1:])
