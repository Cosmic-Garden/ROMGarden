# SPDX-License-Identifier: GPL-3.0-only
"""Copy managed games into a fresh private preview after package checks."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").digest()


def inventory(folder):
    files = {}
    for path in folder.rglob("*"):
        if path.is_symlink() or path.is_junction():
            raise ValueError("Linked paths cannot be copied safely.")
        if path.is_file() and path.name != "game.lock":
            stat = path.stat()
            files[path.relative_to(folder)] = (stat.st_size, stat.st_mtime_ns)
    return files


def carry(target, sources):
    root = Path(__file__).resolve().parents[1]
    target = target.resolve(strict=True)
    if target.parent != root / "Builds" or not target.name[:3].isdigit():
        raise ValueError("Expected a numbered local build.")
    library = target / "Library"
    if library.is_symlink() or library.is_junction() or (library.exists() and any(library.iterdir())):
        raise ValueError("Refusing to overwrite an existing library.")
    entries = {}
    for source in sources:
        base = source.resolve(strict=True) / "Library"
        if base.is_symlink() or base.is_junction() or base == library:
            raise ValueError("Invalid library source.")
        for game in base.iterdir():
            if game.is_symlink() or game.is_junction():
                raise ValueError("Unexpected link in library.")
            if not (game / "game.json").is_file():
                continue
            files = inventory(game)
            game_id = json.loads((game / "game.json").read_text(encoding="utf-8-sig"))["id"]
            if game_id in entries:
                raise ValueError("Duplicate game ID. Select the current source for this game.")
            entries[game_id] = game, files
    if not entries:
        raise ValueError("No imported games found.")
    count = 0
    with tempfile.TemporaryDirectory(dir=target) as temp:
        stage = Path(temp) / "Library"
        stage.mkdir()
        for game, files in entries.values():
            dest = stage / game.name
            dest.mkdir()
            for relative in files:
                src = game / relative
                out = dest / relative
                out.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, out)
                if digest(src) != digest(out):
                    raise IOError("Copy verification failed.")
                count += 1
        if any(inventory(game) != files for game, files in entries.values()):
            raise IOError("Source changed during copy. Close all players and retry.")
        if library.exists():
            library.rmdir()  # Only succeeds if still empty.
        stage.rename(library)
    print(f"Verified {count} files in {len(entries)} imported games.")


if __name__ == "__main__":
    if len(sys.argv) < 3 or os.environ.get("CI"):
        sys.exit("Local only. Usage: carry_library.py NEW_BUILD SOURCE [SOURCE ...]")
    destination = Path(sys.argv[1]).resolve(strict=True)
    if sys.argv[2:] == ["--previous"]:
        marker = destination.parent / ".carry-library"
        previous = marker.read_text(encoding="utf-8-sig").strip()
        source = (destination.parent / previous).resolve(strict=True)
        if source.parent != destination.parent or not source.name[:3].isdigit():
            sys.exit("Invalid previous preview.")
        carry(destination, [source])
        temporary = marker.with_suffix(".tmp")
        with temporary.open("x", encoding="utf-8") as output:
            output.write(destination.name)
        temporary.replace(marker)
    else:
        carry(destination, [Path(arg) for arg in sys.argv[2:]])
