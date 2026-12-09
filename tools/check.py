#!/usr/bin/env python3
"""Static checks: the byte signature in client.dll, the built DLL, the dist output.

  python3 tools/check.py [--client /path/to/client.dll]
"""
import argparse
import re
import struct
import subprocess
import sys
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CLIENT = "/mnt/SteamLibrary/Titanfall2/bin/x64_retail/client.dll"
EXPECTED_RVA = 0x4B6CBA  # patch site in the client.dll the plugin was written against
EXPECTED_RET = 0x4B6D1A
SIG = (
    rb"\x41\x80\xBF\x95\x00\x00\x00\x00\x74.\x48\x8B\x05....\x83\x78\x5C\x00\x74."
    rb"\x41\x8B\x9E\xD3\x02\x00\x00\xEB.\x41\x83\x7F\x08\x01"
)


def pe_sections(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    optsize = struct.unpack_from("<H", data, pe + 20)[0]
    sec = pe + 24 + optsize
    for i in range(nsec):
        name, vsize, va, rawsize, rawptr = struct.unpack_from("<8sIIII", data, sec + 40 * i)
        chars = struct.unpack_from("<I", data, sec + 40 * i + 36)[0]
        yield name, vsize, va, rawsize, rawptr, chars


def check_client(path):
    data = Path(path).read_bytes()
    hits = []
    for name, vsize, va, rawsize, rawptr, chars in pe_sections(data):
        if chars & 0x20000000:  # executable
            for m in re.finditer(SIG, data[rawptr:rawptr + rawsize], re.S):
                hits.append(va + m.start() + 23)
    assert len(hits) == 1, f"signature must match exactly once, got {len(hits)}"
    site = hits[0]
    assert site == EXPECTED_RVA, f"patch site 0x{site:X}, expected 0x{EXPECTED_RVA:X}"
    for name, vsize, va, rawsize, rawptr, chars in pe_sections(data):
        if va <= site < va + vsize:
            off = rawptr + site - va
            rel = struct.unpack_from("<b", data, off + 8)[0]
            assert site + 9 + rel == EXPECTED_RET, "return target"
    print(f"PASS client.dll: unique signature, patch site RVA 0x{site:X}, return RVA 0x{EXPECTED_RET:X}")


def check_dll():
    dll = ROOT / "build/paws.isinmatch.dll"
    out = subprocess.run(["objdump", "-p", str(dll)], capture_output=True, text=True, check=True).stdout
    assert "CreateInterface" in out, "CreateInterface not exported"
    deps = set(re.findall(r"DLL Name: (\S+)", out))
    allowed = {"KERNEL32.dll", "msvcrt.dll", "api-ms-win-crt-private-l1-1-0.dll"}
    odd = {d for d in deps if d not in allowed and not d.lower().startswith("api-ms-win-crt")}
    assert not odd, f"unexpected DLL imports: {odd}"
    print(f"PASS dll: exports CreateInterface, imports {sorted(deps)}")


def check_dist():
    folder = ROOT / "dist/paws.isinmatch"
    expected = {"plugins/paws.isinmatch.dll", "mods/paws.isinmatch/mod.json", "mods/paws.isinmatch/README.md"}
    got = {p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file()}
    assert got == expected, f"dist folder files: {got}"
    with ZipFile(ROOT / "dist/paws.isinmatch.zip") as z:
        names = set(z.namelist())
    assert names == expected, f"zip entries: {names}"
    print("PASS dist: folder and zip contents")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--client", default=DEFAULT_CLIENT)
    args = ap.parse_args()
    if Path(args.client).exists():
        check_client(args.client)
    else:
        print(f"SKIP client.dll check ({args.client} not found)")
    if (ROOT / "build/paws.isinmatch.dll").exists():
        check_dll()
    if (ROOT / "dist/paws.isinmatch.zip").exists():
        check_dist()


if __name__ == "__main__":
    main()
