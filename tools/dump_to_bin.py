#!/usr/bin/env python3
"""Convert a single marked 256-byte serial dump into a raw binary."""
import argparse
import re
from pathlib import Path

def parse(text, kind):
    blocks = re.findall(r"BEGIN " + kind + r"\b(.*?)END " + kind + r"\b", text, re.S)
    if len(blocks) != 1:
        raise ValueError(f"Expected exactly one BEGIN/END {kind} block, found {len(blocks)}")
    rows = {}
    for line in blocks[0].splitlines():
        m = re.search(r"(?<![0-9A-Fa-f])([0-9A-Fa-f]{2}):\s+((?:[0-9A-Fa-f]{2}[ \t]+){15}[0-9A-Fa-f]{2})\s*$", line)
        if not m:
            continue
        address = int(m[1], 16)
        if address in rows:
            raise ValueError(f"Duplicate row {address:02X}")
        rows[address] = bytes.fromhex(m[2])
    if set(rows) != set(range(0, 256, 16)):
        raise ValueError("Incomplete or invalid dump")
    return b"".join(rows[i] for i in range(0,256,16))

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("input",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--kind",choices=["ORIGINAL","CURRENT","PROPOSED","VERIFIED"],default="ORIGINAL")
    a = p.parse_args()
    try:
        data = parse(a.input.read_text(encoding="utf-8-sig"),a.kind)
        with a.output.open("xb") as f: f.write(data)
    except (ValueError,OSError) as exc: p.error(str(exc))
    print("Saved 256 bytes:",a.output)
