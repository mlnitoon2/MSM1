#!/usr/bin/env python3
import hashlib
from pathlib import Path
import sys
import zipfile

apk, stage = map(Path, sys.argv[1:])
index = (stage / "asset-index.txt").read_bytes()
with zipfile.ZipFile(apk) as archive:
    names = archive.namelist()
    if "lib/arm64-v8a/libmsm1.so" not in names:
        raise ValueError("ARM64 native library missing")
    if archive.read("assets/asset-index.txt") != index:
        raise ValueError("Packaged asset index changed")
    for line in index.decode("utf-8").splitlines():
        digest, path = line.split("\t", 1)
        if hashlib.sha256(archive.read("assets/" + path)).hexdigest() != digest:
            raise ValueError("Packaged asset mismatch: " + path)
print("ARM64 library and all indexed assets verified")
