"""Puts a map's own scripts inside its .kfclvl, as script programs (docs/MAP-SCRIPTS.md).

    python add_map_scripts.py IN.kfclvl SCRIPTS_DIR OUT.kfclvl

SCRIPTS_DIR holds <16 hex>.ecsp files, as EchoConstruct exports them. The map loader checks and runs them while the map is
live; the DLLs in bin\\win10\\scripts are never touched. A script already in IN is replaced, also one that was a DLL. OUT
keeps every other member as it is and asks for a map loader that knows script programs.
Run it last: a map rebuilt from an older one comes out without its scripts.
"""
import hashlib
import json
import re
import shutil
import sys
import zipfile
from pathlib import Path

DIR = "overlay/scripts/"
LOADER = 3  # the first map loader version that runs script programs


def main(src, scripts_dir, out):
    src, out = Path(src), Path(out)
    programs = {p.stem.lower(): p.read_bytes() for p in sorted(Path(scripts_dir).glob("*.ecsp"))}
    bad = [n for n in programs if not re.fullmatch("[0-9a-f]{16}", n)]
    if bad or not programs:
        sys.exit(f"no scripts, or not named <16 hex>.ecsp: {bad}")
    if src.resolve() == out.resolve():
        sys.exit("OUT must not be IN")
    if src.stem != out.stem:
        sys.exit("OUT must have the same file name as IN (the loader checks it)")
    ours = {f"{DIR}{n}.{kind}" for n in programs for kind in ("dll", "ecsp")}
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(".tmp")
    with zipfile.ZipFile(src) as zin, zipfile.ZipFile(tmp, "w") as zout:
        m = json.loads(zin.read("manifest.json"))
        digest = {n: hashlib.sha256(b).hexdigest() for n, b in programs.items()}
        entries = {s["asset"]: s for s in m["scripts"]}
        entries.update({n: {"asset": n, "kind": "program", "sha256": digest[n]} for n in programs})
        m["scripts"] = [entries[k] for k in sorted(entries)]
        m["members"] = [e for e in m["members"] if e["path"] not in ours] + [
            {"path": f"{DIR}{n}.ecsp", "size": len(b), "sha256": digest[n]} for n, b in programs.items()]
        m["members"].sort(key=lambda e: e["path"])
        m["loader_min"] = m["loader_max"] = LOADER
        if "+evr-scripts" not in m["version"]:
            m["version"] += "+evr-scripts"

        def info(name, method):
            zi = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            zi.create_system = 0
            zi.compress_type = method
            return zi

        zout.writestr(info("manifest.json", zipfile.ZIP_DEFLATED), json.dumps(m, indent=2).encode() + b"\n")
        for i in zin.infolist():
            if i.filename == "manifest.json" or i.filename in ours:
                continue
            zi = info(i.filename, i.compress_type)
            zi.file_size = i.file_size
            with zin.open(i) as a, zout.open(zi, "w") as b:
                shutil.copyfileobj(a, b, 1 << 22)
        for n, b in programs.items():
            zout.writestr(info(f"{DIR}{n}.ecsp", zipfile.ZIP_DEFLATED), b)
    tmp.replace(out)
    print(f"{out}: {len(programs)} scripts, {out.stat().st_size} bytes, version {m['version']}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
