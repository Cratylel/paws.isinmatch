#!/usr/bin/env python3
"""Build tools/probe.cpp and run it under wine against the built plugin.

  python3 tools/probe.py [--client /path/to/client.dll] [--wine wine]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--client", default="/mnt/SteamLibrary/Titanfall2/bin/x64_retail/client.dll")
    ap.add_argument("--wine", default=shutil.which("wine") or "wine")
    args = ap.parse_args()

    cxx = os.environ.get("MINGW_CXX") or shutil.which("x86_64-w64-mingw32-g++")
    if not cxx:
        sys.exit("No cross compiler. Install mingw-w64-gcc or set MINGW_CXX.")
    plugin = ROOT / "build/paws.isinmatch.dll"
    if not plugin.exists():
        sys.exit("Build the plugin first: python3 tools/package.py")

    work = Path(tempfile.mkdtemp(prefix="isinmatch-probe-"))
    try:
        exe = work / "probe.exe"
        subprocess.run([cxx, "-std=c++17", "-O1", "-static", "-o", str(exe), str(ROOT / "tools/probe.cpp")], check=True)
        # Private, throwaway prefix. No game prefix is touched.
        env = dict(os.environ, WINEPREFIX=str(work / "prefix"), WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=d")
        shutil.copyfile(args.client, work / "clientcopy.dll")
        shutil.copyfile(plugin, work / "plugin.dll")
        proc = subprocess.run(
            [args.wine, str(exe), str(work / "plugin.dll"), str(work / "clientcopy.dll")],
            env=env, capture_output=True, text=True, timeout=300,
        )
        print(proc.stdout, end="")
        print(proc.stderr, end="", file=sys.stderr)
        subprocess.run([args.wine.replace("wine", "wineserver") if "wine" in args.wine else "wineserver", "-k"], env=env, capture_output=True)
        sys.exit(proc.returncode)
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
