#!/usr/bin/env python3
"""Format tracked first-party native and Android source files."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--clang-format", default="clang-format")
    args = parser.parse_args()
    exe = shutil.which(args.clang_format)
    if not exe:
        parser.error("Install clang-format 18 or specify its executable.")
    root = Path(__file__).resolve().parents[1]
    suffixes = {".c", ".cc", ".cpp", ".h", ".hpp", ".inc", ".java"}
    folders = {"src", "include", "tests", "tools", "android"}
    tracked = subprocess.check_output(["git", "ls-files", "-z"], cwd=root).split(b"\0")
    files = sorted(str(root / p) for raw in tracked if raw
                   for p in [Path(os.fsdecode(raw))]
                   if p.parts[0] in folders and p.suffix in suffixes and (root / p).is_file())
    options = ["--dry-run", "--Werror"] if args.check else ["-i"]
    for offset in range(0, len(files), 40):
        subprocess.run([exe, "--style=file", *options, *files[offset:offset+40]], cwd=root, check=True)
    print(f"{'Checked' if args.check else 'Formatted'} {len(files)} tracked source files")

if __name__ == "__main__":
    main()
