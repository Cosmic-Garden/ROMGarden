# SPDX-License-Identifier: GPL-3.0-only
"""Copy managed games into a fresh private preview after package checks."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import uuid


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


def combine_mod(stage, entries, base_id, mod_id):
    """Combine only explicitly chosen, verified copies in a fresh staging tree."""
    base, mod = (stage / entries[key][0].name for key in (base_id, mod_id))
    original, overlay = (json.loads((p / "game.json").read_text(encoding="utf-8-sig"))
                         for p in (base, mod))
    if base == mod or original.get("modTitleId") or not overlay.get("modTitleId"):
        raise ValueError("Expected an original and a standalone mod.")
    if any("variants" in m or "variant" in m or m.get("history") for m in (original, overlay)):
        raise ValueError("Expected two unmodified v1.3.0 entries.")
    for folder, meta in ((base, original), (mod, overlay)):
        revision = str(uuid.UUID(meta["revision"]))
        image = folder / "Game" / revision / meta["rom"]
        if (image.parent != folder / "Game" / revision or image.suffix.lower() not in (".3ds", ".cci")
                or digest(image).hex() != original["sha256"] or meta["sha256"] != original["sha256"]):
            raise ValueError("Base and mod cartridges must match.")
    with image.open("rb") as stream:
        stream.seek(264)
        title = stream.read(8)[::-1].hex().upper()
    if title != overlay["modTitleId"] or not (mod / "Azahar/load/mods" / title).is_dir():
        raise ValueError("Missing or mismatched overlay.")
    key = uuid.UUID(mod_id).hex[:8]
    variant = base / "M" / key
    variant.parent.mkdir(exist_ok=True)
    # The original library remains untouched. Only discard the staging
    # duplicate when the new library is published and TemporaryDirectory exits.
    image.rename(stage.parent / "duplicate.3ds")
    data = mod / "Game" / revision / "Data"
    if data.exists():
        data.rename(mod / "Data")
    mod.rename(variant)
    previous = {}
    for field in ("title", "cover", "icon"):
        if field in original:
            previous[field] = original.pop(field)
        if field in overlay:
            value = overlay[field]
            if field != "title":
                if Path(value).name != value or ":" in value or value in (".", ".."):
                    raise ValueError("Invalid artwork name.")
                (variant / value).rename(base / (key + "-" + value))
                value = key + "-" + value
            original[field] = value
    original.update(variant=key, variants={"base": previous}, modTitleId=title)
    (base / "game.json").write_text(json.dumps(original, indent=2), encoding="utf-8")


def carry(target, sources, combine=None):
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
        if combine:
            combine_mod(stage, entries, *combine)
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
    if sys.argv[2] == "--previous":
        combine = None
        if len(sys.argv) != 3:
            if len(sys.argv) != 6 or sys.argv[3] != "--combine":
                sys.exit("Expected --previous [--combine BASE_ID MOD_ID]")
            combine = sys.argv[4:]
        marker = destination.parent / ".carry-library"
        previous = marker.read_text(encoding="utf-8-sig").strip()
        source = (destination.parent / previous).resolve(strict=True)
        if source.parent != destination.parent or not source.name[:3].isdigit():
            sys.exit("Invalid previous preview.")
        carry(destination, [source], combine)
        temporary = marker.with_suffix(".tmp")
        with temporary.open("x", encoding="utf-8") as output:
            output.write(destination.name)
        temporary.replace(marker)
    else:
        carry(destination, [Path(arg) for arg in sys.argv[2:]])
