"""Install native games side by side, including variants with the same DS code."""
from pathlib import Path
import re
import shutil


def install(game, collection):
    game = Path(game)
    code, key = (game / "roms.txt").read_text().split()
    if not re.fullmatch(r"[A-Z0-9]{4}", code) or not re.fullmatch(r"[a-fA-F0-9]{16}", key):
        raise ValueError("Invalid native game manifest in %s" % game)
    dest = Path(collection) / game.name / key.lower()
    dest.mkdir(parents=True, exist_ok=True)
    for src in game.iterdir():
        if src.is_file() and src.parent != dest:
            shutil.copy2(src, dest / src.name)
    return dest
