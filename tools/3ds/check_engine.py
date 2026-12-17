#!/usr/bin/env python3
"""FullDex: that 3DS engine pieces come from the pocket-native commit pinned in tools/3ds/engine.txt.

    tools/3ds/check_engine.py <folder or archive> [...]

Each folder (a 3ds/program, a FullDex Builder's tools/) or archive (.zip, .tar.xz, .tar.gz: a FullDex
Builder download, a release package) must hold an engine-commit.txt, written by tools/3ds/build_engine.sh,
naming the pinned commit. 1.9.2 and 1.9.3 shipped new title profiles on an older engine (#262, #264,
#372): nothing checked the program itself. Exits 1 on a missing or different stamp."""
import sys, tarfile, zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent


def pinned():
    for line in (HERE / "engine.txt").read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            return line.split()[0]
    raise SystemExit("error: tools/3ds/engine.txt has no commit")


def stamps(path: Path):
    """(where, commit) for every engine-commit.txt in a folder or an archive."""
    if path.is_dir():
        return [(str(f), f.read_text().strip()) for f in sorted(path.rglob("engine-commit.txt"))]
    name = path.name.lower()
    if name.endswith(".zip"):
        with zipfile.ZipFile(path) as z:
            return [(f"{path}!{n}", z.read(n).decode().strip()) for n in z.namelist() if n.endswith("engine-commit.txt")]
    if name.endswith((".tar.xz", ".tar.gz", ".tgz", ".tar")):
        with tarfile.open(path) as t:
            return [(f"{path}!{m.name}", t.extractfile(m).read().decode().strip())
                    for m in t.getmembers() if m.isfile() and m.name.endswith("engine-commit.txt")]
    raise SystemExit(f"error: {path}: not a folder or a .zip / .tar archive")


def main(args):
    if not args:
        print(__doc__)
        return 2
    pin, bad = pinned(), 0
    for arg in args:
        found = stamps(Path(arg))
        if not found:
            print(f"error: {arg}: no engine-commit.txt (not built by tools/3ds/build_engine.sh)")
            bad += 1
        for where, commit in found:
            if commit != pin:
                print(f"error: {where}: engine {commit[:12] or '(empty)'}, but tools/3ds/engine.txt pins {pin[:12]}")
                bad += 1
            else:
                print(f"ok: {where}: engine {pin[:12]}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
