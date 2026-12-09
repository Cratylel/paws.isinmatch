#!/usr/bin/env python3
"""Compile the plugin and package it as dist/paws.isinmatch/ and dist/paws.isinmatch.zip.

Compiler: $MINGW_CXX, else x86_64-w64-mingw32-g++ (mingw-w64 cross compiler).
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
NAME = "paws.isinmatch"
BUILD = ROOT / "build"
DIST = ROOT / "dist"
DLL = BUILD / f"{NAME}.dll"


def compile_plugin():
    cxx = os.environ.get("MINGW_CXX") or shutil.which("x86_64-w64-mingw32-g++")
    if not cxx:
        sys.exit("No cross compiler. Install mingw-w64-gcc or set MINGW_CXX.")
    BUILD.mkdir(exist_ok=True)
    cmd = [
        cxx, "-std=c++17", "-O2", "-shared", "-Wall", "-Wextra",
        "-fno-exceptions", "-fno-rtti",
        "-static", "-static-libgcc", "-static-libstdc++", "-s",
        "-o", str(DLL), str(ROOT / "src/paws_isinmatch.cpp"),
    ]
    subprocess.run(cmd, check=True)


def build_dist():
    """dist/paws.isinmatch/ mirrors R2Northstar: mods/paws.isinmatch/ and plugins/.

    The zip holds the same tree with mods/ and plugins/ at its root, so it can be
    extracted straight into R2Northstar.
    """
    folder = DIST / NAME
    if DIST.exists():
        shutil.rmtree(DIST)
    mod_dir = folder / "mods" / NAME
    mod_dir.mkdir(parents=True)
    (folder / "plugins").mkdir()
    shutil.copyfile(ROOT / "mod/mod.json", mod_dir / "mod.json")
    shutil.copyfile(ROOT / "README.md", mod_dir / "README.md")
    shutil.copyfile(DLL, folder / "plugins" / f"{NAME}.dll")

    target = DIST / f"{NAME}.zip"
    files = sorted(p for p in folder.rglob("*") if p.is_file())
    with ZipFile(target, "w", compression=ZIP_DEFLATED) as archive:
        for source in files:
            entry = ZipInfo(source.relative_to(folder).as_posix(), (2026, 12, 9, 0, 0, 0))
            entry.compress_type = ZIP_DEFLATED
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, source.read_bytes())
    print(folder)
    print(target)


def main():
    compile_plugin()
    build_dist()


if __name__ == "__main__":
    main()
