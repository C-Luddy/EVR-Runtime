"""Writes keys/pack_libraries.inc: the compiled libraries that Quest packs may bring (docs/MAP-SCRIPTS.md).

    python -I pack_libraries.py content-combat.zip content-xmas.zip [more.zip ...]

Give it every pack version players may still have. The list is made new from exactly these files, so a library that is in
none of them goes out of it. Look at the diff before you commit: each new line is a program that every headset will run.
"""
import hashlib
import json
import sys
import zipfile
from pathlib import Path

OUT = Path(__file__).resolve().parents[3] / "keys" / "pack_libraries.inc"
HEAD = """\
// The compiled libraries a Quest content pack may bring: sha256 of the whole file, pack, version, name. A pack with any
// other library is not used. Loader and runtime are built with this list. Made by runtime/tools/quest_packs/pack_libraries.py.
"""


def main(packs):
    rows = {}
    for path in packs:
        with zipfile.ZipFile(path) as z:
            pack = json.loads(z.read("pack.json"))
            for name in sorted(n for n in z.namelist() if n.endswith(".so")):
                digest = hashlib.sha256(z.read(name)).hexdigest()
                if pack["files"][name]["sha256"].lower() != digest:
                    sys.exit(f"{path}: {name} is not the file pack.json lists")
                rows.setdefault(digest, f'"{digest}",  // {pack["id"]} {pack["version"]} {Path(name).name}\n')
    OUT.write_text(HEAD + "".join(rows.values()), encoding="utf-8", newline="\n")
    print(f"{OUT}: {len(rows)} libraries")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
