"""Assemble the offline MV3 extension from the packaged CPU engine or --local."""
import argparse
import hashlib
from pathlib import Path
import shutil
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
PACKAGE = "oneocr-1.2.0-nomodel-wasm"
APP = ("manifest.json", "sw.js", "offscreen.html", "offscreen.js", "options.html",
       "options.js", "opfs.js", "popup.html", "popup.js")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local", action="store_true", help="use a custom build in build/wasm/")
    args = parser.parse_args()
    out = ROOT / "build" / "extension"
    runtime = ROOT / "build" / "wasm"
    archive = ROOT / "packages" / (PACKAGE + ".zip")
    checksums = (ROOT / "SHA256SUMS").read_text(encoding="utf-8").splitlines()
    if hashlib.sha256(archive.read_bytes()).hexdigest() + "  packages/" + archive.name not in checksums:
        raise SystemExit("The packaged CPU SDK failed its checksum.")
    out.mkdir(parents=True, exist_ok=True)
    for name in APP:
        shutil.copyfile(ROOT / "web" / "extension" / name, out / name)
    shutil.copyfile(ROOT / "web" / "worker.js", out / "worker.js")
    with ZipFile(archive) as sdk:
        for name in ("oneocr.mjs", "oneocr.wasm"):
            data = (runtime / name).read_bytes() if args.local else sdk.read(PACKAGE + "/" + name)
            (out / name).write_bytes(data)
        for member in sdk.namelist():
            rel = member.split("/", 1)[1]
            if rel in ("LICENSE", "THIRD_PARTY_NOTICES.md") or rel.startswith(("licenses/", "wordlists/")):
                dest = out / rel
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(sdk.read(member))
    print("Load unpacked from", out)


if __name__ == "__main__":
    main()
