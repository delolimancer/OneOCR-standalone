"""Check all eight SDK archives in packages/ without extracting them."""
import hashlib
from pathlib import Path, PurePosixPath
import re
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = "oneocr-1.2.0-nomodel-"
TARGETS = ("win-x64", "win-arm64", "linux-x64", "linux-arm64",
           "macos-x64", "macos-arm64", "wasm", "webgpu")
BLOCKED = re.compile(
    r"(^|/)(models?|resources|extracted|\.git|__pycache__)(/|$)|"
    r"\.(onemodel|onnx|ort|pb|prototxt|bin|info|pyc|zip|7z|tar|gz)(\.|$)|"
    r"(^|/)(oneocr\.dll|manifest\.json|config_dump\.txt)$|"
    r"_(char2ind|char2inschar|checkbox_cal|handwritten_calibration_map)\.txt$", re.I)


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def sums(data):
    result = {}
    for row in data.decode("utf-8").splitlines():
        digest, name = row.split("  ", 1)
        require(name not in result and re.fullmatch("[0-9a-f]{64}", digest),
                f"Invalid checksum entry for {name}")
        result[name] = digest
    return result


def verify(target, checks):
    stem = PREFIX + target
    is_tar = target.startswith(("linux-", "macos-"))
    name = "packages/" + stem + (".tar.gz" if is_tar else ".zip")
    package = ROOT / name
    require(hashlib.sha256(package.read_bytes()).hexdigest() == checks.get(name),
            f"Hash mismatch for {name}")
    hashes, links = {}, {}
    expected = None
    with (tarfile.open(package, "r:gz") if is_tar else zipfile.ZipFile(package)) as sdk:
        for entry in (sdk if is_tar else sdk.infolist()):
            path = entry.name if is_tar else entry.filename
            root, _, rel = path.partition("/")
            require(root == stem and rel and not BLOCKED.search(rel)
                    and "\\" not in rel and ":" not in rel
                    and not set(rel.split("/")).intersection({"", ".", ".."})
                    and rel not in hashes and rel not in links, f"Unexpected entry {path}")
            if is_tar and entry.issym():
                dest = entry.linkname
                require(re.fullmatch(r"libonnxruntime[.0-9a-z]+", dest)
                        and rel.startswith("lib/libonnxruntime"), f"Unexpected link {path}")
                links[rel] = str(PurePosixPath(rel).parent / dest)
                continue
            if is_tar:
                require(entry.isfile(), f"Unexpected member type {path}")
                if rel in ("oneocr", "bin/oneocr_cli"):
                    require(entry.mode & 0o111, f"Missing execute permission on {path}")
                data = sdk.extractfile(entry).read()
            else:
                require(not entry.is_dir() and (entry.external_attr >> 28) != 10, f"Unexpected member {path}")
                data = sdk.read(entry)
            if rel == "SHA256SUMS":
                expected = sums(data)
            hashes[rel] = hashlib.sha256(data).hexdigest()
    hashes.pop("SHA256SUMS", None)
    require(hashes == expected, f"File checksums differ in {name}")
    require(all(dst in hashes for dst in links.values()), f"Missing library link target in {name}")
    required = {"README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "oneocr_extract.py",
                "wordlists/lexicon.oolx", "wordlists/wordseq.oolx", "wordlists/README.md"}
    if target in ("wasm", "webgpu"):
        required.update(("sdk.js", "sdk.d.ts", "index.html", "serve.py", "oneocr.js", "oneocr.d.ts", "worker.js"))
        stems = ["oneocr_gpu"] if target == "webgpu" else ["oneocr", "oneocr_st"]
        pairs = {s + ext for s in stems for ext in (".mjs", ".wasm")}
        require(pairs == {k for k in hashes if k.endswith((".mjs", ".wasm"))}, f"Wrong web modules in {name}")
    else:
        required.update(("INTEGRATE.md", "OneOCRConfig.cmake", "CMakeLists.txt", "include/oneocr_core.h",
                         "sdk/c/example.c", "sdk/cpp/oneocr.hpp", "sdk/cpp/example.cpp", "sdk/python/oneocr.py",
                         "selftest/expected.json", "selftest/images/en_small_line.ppm"))
        if target.startswith("win-"):
            required.update(("OneOCR-Setup.exe", "bin/oneocr_cli.exe", "bin/oneocr_core.dll",
                             "bin/onnxruntime.dll", "lib/oneocr_core.lib"))
        else:
            ext = ".so" if target.startswith("linux-") else ".dylib"
            required.update(("oneocr", "bin/oneocr_cli", "lib/oneocr_core" + ext, "lib/libonnxruntime" + ext))
    missing = required - set(hashes) - set(links)
    require(not missing, f"Missing files in {name}: {missing}")
    print("OK", name, len(hashes), "checksums")
    return name


if __name__ == "__main__":
    checks = sums((ROOT / "SHA256SUMS").read_bytes())
    names = {verify(t, checks) for t in TARGETS}
    found = {p.relative_to(ROOT).as_posix() for p in (ROOT / "packages").iterdir()}
    require(names == set(checks) == found, "Unexpected package list")
    print("All eight SDK archives verified.")
