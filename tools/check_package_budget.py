#!/usr/bin/env python3
"""Check the aggregate size of a staged GMC Engine package."""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

GIB = 1024 ** 3
LIMITS = {"pc": 15 * GIB, "mobile": 10 * GIB}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=sorted(LIMITS))
    parser.add_argument("path", type=Path, help="file or staged package directory")
    args = parser.parse_args()

    target = args.path
    if not target.exists():
        print(f"ERROR: package path does not exist: {target}", file=sys.stderr)
        return 2

    files = [target] if target.is_file() else [p for p in target.rglob("*") if p.is_file()]
    total = sum(p.stat().st_size for p in files)
    limit = LIMITS[args.platform]
    print(f"GMC {args.platform} package: {total / GIB:.3f} GiB / {limit / GIB:.0f} GiB")
    print(f"Files measured: {len(files)}")
    if total > limit:
        print("ERROR: package exceeds the agreed installation budget.", file=sys.stderr)
        return 1
    print("PASS: package is within the agreed size budget.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
