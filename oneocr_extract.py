"""Decrypt oneocr.onemodel (Windows Snipping Tool OCR) into plain files.

Run from the directory that contains your own oneocr.onemodel, or specify
both paths explicitly. Extraction uses local files only.
"""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

try:
    from Crypto.Cipher import AES
except ImportError:
    AES = None

IV = b"Copyright @ OneO"
MAGIC = 0x252B081A4A
PASSWORD = b'kj)TGtrK>f]b[Piow.gU+nC@s' + b'"' * 6 + b"4"
MAX_BYTES = 1 << 30


class Reader:
    def __init__(self, data, name="buffer"):
        self.data, self.pos, self.name = memoryview(data), 0, name

    def take(self, n):
        if n < 0 or self.pos + n > len(self.data):
            raise ValueError(f"{self.name}: read past end ({self.pos}+{n} > {len(self.data)})")
        out = self.data[self.pos:self.pos + n]
        self.pos += n
        return bytes(out)

    def u64(self):
        return struct.unpack("<Q", self.take(8))[0]

    def blob(self):
        n = self.u64()
        if n > MAX_BYTES:
            raise ValueError(f"{self.name}: blob too large ({n})")
        return self.take(n)

    def done(self):
        return self.pos == len(self.data)


def _aes(key, data, mode):
    if AES is None:
        raise ImportError("Install PyCryptodome with python -m pip install pycryptodome")
    if mode == "cbc":
        data = data[:len(data) // 16 * 16]
        return AES.new(key, AES.MODE_CBC, iv=IV).decrypt(data)
    return AES.new(key, AES.MODE_CFB, iv=IV, segment_size=128).decrypt(data)


def decrypt_record(record, password=None, salted=True, mode="cbc"):
    """Decrypt one record.

    Observed from oneocr.dll (Snipping Tool 11.2609) via BCrypt hooks:
      password record: salt:16 | ct          key = SHA256(password || salt)
                       plaintext = len:u64 total:u64 magic:u64 payload
      keyed record:    salt:16 | header:16 | ct   (salt absent when unsalted)
                       key = SHA256(header || salt), header = len:u64 total:u64
                       plaintext = magic:u64 payload
      cipher: AES-256-CBC, IV = b"Copyright @ OneO", PKCS#7 padding (older builds: CFB128).
    """
    r = Reader(record, "record")
    salt = r.take(16) if salted else b""
    header = None if password is not None else r.take(16)
    key = hashlib.sha256((password if password is not None else header) + salt).digest()
    plain = _aes(key, r.take(len(record) - r.pos), mode)
    p = Reader(plain, "plaintext")
    if header is not None:
        length, total = struct.unpack("<QQ", header)
    else:
        length, total = p.u64(), p.u64()
    magic = p.u64()
    if magic != MAGIC:
        raise ValueError(f"bad magic 0x{magic:x} (wrong key or mode?)")
    if total != length + 24 or length > MAX_BYTES:
        raise ValueError(f"bad lengths len={length} total={total}")
    payload = p.take(length)
    rest = len(plain) - p.pos
    if mode == "cfb" and rest:
        raise ValueError("trailing bytes after payload")
    if mode == "cbc" and rest > 16:
        raise ValueError(f"too much padding ({rest})")
    return payload


def detect_mode(data):
    f = Reader(data, "file")
    rec = f.blob()
    for mode in ("cbc", "cfb"):
        try:
            decrypt_record(rec, password=PASSWORD, mode=mode)
            return mode
        except ValueError:
            pass
    raise ValueError("could not decrypt index with CBC or CFB - key changed?")


def decode_onemodel(data):
    mode = detect_mode(data)
    f = Reader(data, "file")
    index = Reader(decrypt_record(f.blob(), password=PASSWORD, mode=mode), "index")
    body = f.blob()
    if not f.done():
        raise ValueError("trailing bytes after body")
    config = decrypt_record(index.blob(), mode=mode)
    count = index.u64()
    if not 1 <= count <= 4096:
        raise ValueError(f"bad resource count {count}")
    resources, nxt, seen = [], 0, set()
    for i in range(count):
        name = decrypt_record(index.blob(), salted=False, mode=mode).decode("utf-8")
        offset, length = index.u64(), index.u64()
        flag = index.take(1)[0]
        if flag != 1 or not name or "\0" in name or name in seen:
            raise ValueError(f"bad resource entry #{i}: {name!r} flag={flag}")
        if offset != nxt or offset + length > len(body):
            raise ValueError(f"resource #{i} not contiguous / out of range")
        seen.add(name)
        nxt = offset + length
        resources.append((name, decrypt_record(body[offset:offset + length], mode=mode)))
    if not index.done() or nxt != len(body):
        raise ValueError("index/body not fully consumed")
    return mode, config, resources


def main():
    ap = argparse.ArgumentParser(description="Prepare a local OneOCR model folder from your own file.")
    ap.add_argument("onemodel", nargs="?", type=Path, default=Path("oneocr.onemodel"),
                    help="input file (default: ./oneocr.onemodel)")
    ap.add_argument("out", nargs="?", type=Path, default=Path("model"),
                    help="new or empty output folder (default: ./model)")
    a = ap.parse_args()
    out = a.out
    if not a.onemodel.is_file():
        ap.error(f"Missing input {a.onemodel}. Supply your own oneocr.onemodel from Windows Snipping Tool.")
    if out.exists() and (not out.is_dir() or any(out.iterdir())):
        ap.error(f"{out} already exists. Reuse an extracted folder for OCR or select a new output folder.")
    try:
        src = a.onemodel.read_bytes()
        mode, config, resources = decode_onemodel(src)
    except (ImportError, OSError, ValueError) as exc:
        ap.error(str(exc))
    print(f"cipher mode: {mode}")
    (out / "resources").mkdir(parents=True, exist_ok=True)
    (out / "config.pb").write_bytes(config)
    manifest = {
        "schema": "oneocr.extract.v1",
        "cipher": mode,
        "sourceSha256": hashlib.sha256(src).hexdigest(),
        "configSha256": hashlib.sha256(config).hexdigest(),
        "resources": [],
    }
    for i, (name, data) in enumerate(resources):
        ext = Path(name.replace("\\", "/")).suffix or ".bin"
        fn = f"{i:03d}_{Path(name.replace(chr(92), '/')).stem}{ext}"
        (out / "resources" / fn).write_bytes(data)
        manifest["resources"].append({"id": i, "originalName": name, "file": fn,
                                      "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
        print(f"{i:3d} {len(data):>10,d}  {name}")
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"config.pb {len(config):,d} bytes; {len(resources)} resources -> {out}")


if __name__ == "__main__":
    try:
        sys.exit(main())
    except OSError as exc:
        sys.exit(f"Cannot write model folder: {exc}")
