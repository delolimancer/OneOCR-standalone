"""Serve the local WebAssembly demo on loopback. Only the demo assets are served.

    python serve.py [PORT] [--no-isolation]

The browser reads the user-selected folder locally. Never serve the model folder.
"""
import argparse
import http.server
from pathlib import Path
from urllib.parse import unquote, urlsplit

HERE = Path(__file__).resolve().parent
ASSETS = {name: HERE / name for name in ("index.html", "oneocr.js", "worker.js")}
for module, folder in (("oneocr", "wasm"), ("oneocr_st", "wasm_st"), ("oneocr_gpu", "wasm_gpu")):
    for ext in (".mjs", ".wasm"):
        filename = module + ext
        # Release assets sit next to this script. Source builds live in build/<target>.
        asset = HERE / filename
        ASSETS[filename] = asset if asset.is_file() else HERE.parent / "build" / folder / filename


class Handler(http.server.SimpleHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".mjs": "text/javascript",
                      ".js": "text/javascript", ".wasm": "application/wasm"}

    def send_head(self):
        name = unquote(urlsplit(self.path).path).lstrip("/") or "index.html"
        self.asset = ASSETS.get(name)
        if self.asset is None or not self.asset.is_file():
            self.send_error(404)
            return None
        return super().send_head()

    def translate_path(self, path):
        return str(self.asset)

    def end_headers(self):
        if self.server.isolate:
            self.send_header("Cross-Origin-Opener-Policy", "same-origin")
            self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", type=int, nargs="?", default=8765)
    parser.add_argument("--no-isolation", action="store_true", help="test the single-thread fallback")
    args = parser.parse_args()
    with http.server.ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        server.isolate = not args.no_isolation
        print(f"http://127.0.0.1:{server.server_port}/", flush=True)
        server.serve_forever()
