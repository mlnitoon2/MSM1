#!/usr/bin/env python3
"""Normalize the original bundle to assets/data/ and create a verified file index."""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import shutil
import stat
import tempfile
import zipfile

REQUIRED = {
    "data/xml_bin/game_manifest.bin",
    "data/xml_bin/market_manifest.bin",
    "data/xml_bin/world_player_manifest.bin",
    "data/xml_bin/world_friend_manifest.bin",
    "data/gfx/menu/loading_bar_full.png",
    "data/audio/music/loading_music.mp3",
    "data/menus/load_full.xml",
    "data/menus/login_base.xml",
    "data/audio/music/world01.mid",
    "data/audio/music/world02.mid",
    "data/audio/music/world03.mid",
    "data/gfx/menu/logging_in.png",
    "data/text/en.utf8",
}
ROOTS = {"audio", "font", "gfx", "particles", "text", "www", "xml", "xml_bin", "xml_resources", "menus", "menu_templates"}


def stage(source, destination):
    destination = destination.resolve()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(source) as archive:
        bad = archive.testzip()
        if bad:
            raise ValueError(f"ZIP CRC failure: {bad}")
        entries = {}
        for entry in archive.infolist():
            raw = entry.filename
            path = PurePosixPath(raw)
            if (path.is_absolute() or ".." in path.parts or "\\" in raw or
                    ":" in raw or "\t" in raw or "\n" in raw or "\r" in raw or
                    stat.S_ISLNK(entry.external_attr >> 16)):
                raise ValueError(f"Unsafe asset entry: {raw}")
            if entry.is_dir() or "__MACOSX" in path.parts or path.name == ".DS_Store":
                continue
            parts = path.parts
            if "data" in parts:
                parts = parts[parts.index("data"):]
            else:
                while parts and parts[0] == "assets":
                    parts = parts[1:]
                if parts and parts[0] in ROOTS:
                    parts = ("data", *parts)
                else:
                    continue
            if len(parts) < 2:
                continue
            relative = PurePosixPath(*parts).as_posix()
            if relative in entries:
                raise ValueError(f"Duplicate asset path: {relative}")
            entries[relative] = entry
        missing = REQUIRED - entries.keys()
        if missing:
            raise ValueError("Missing original assets: " + ", ".join(sorted(missing)))
        if any(entries[name].file_size == 0 for name in REQUIRED):
            raise ValueError("Empty required asset")
        with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
            staged = Path(tmp) / "assets"
            staged.mkdir()
            lines = []
            for relative, entry in sorted(entries.items()):
                content = archive.read(entry)
                if relative.endswith(".mid") and not content.startswith(b"MThd"):
                    raise ValueError(f"Invalid MIDI: {relative}")
                target = staged / relative
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(content)
                lines.append(f"{hashlib.sha256(content).hexdigest()}\t{relative}\n")
            (staged / "asset-index.txt").write_text("".join(lines), encoding="utf-8", newline="\n")
            if destination.exists():
                shutil.rmtree(destination)
            staged.rename(destination)
    print(f"Staged {len(entries)} original data files in {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    stage(args.source, args.destination)
