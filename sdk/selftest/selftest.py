"""OneOCR standalone self-test: checks a release package on this machine (any platform) against the results of the
Windows x64 build. For measured parity with Microsoft's oneocr.dll, see SUPPORT.md. Python 3.8+, standard library
only. Needs the model folder made from your own oneocr.onemodel (not shipped).

    python selftest/selftest.py MODEL_DIR [--keep]

Checks, in this order:
  1. oneocr_cli (bin/) on images/ in the default, accents and best modes, against expected.json;
  2. the Python binding (sdk/python/oneocr.py, through the C API) on images/en_small_line.ppm, 3 runs in one engine
     (results must not change between runs), an image below the 50 px limit (must be an error, not a crash), and
     a model folder that does not exist (must be an error);
Per image: PASS (every line's text equal, boxes within 2 px, confidences within 0.02), DRIFT (texts equal, numbers
outside those tolerances: numerical differences of this CPU / compiler / ONNX Runtime build; report it), DIFF (a text
differs: report it), ERROR (no result). Writes selftest_report.json next to this script (send it with an issue).
Exit code: 0 PASS or DRIFT only, 1 any DIFF / ERROR / failed check, 2 usage."""
import json
import os
import platform
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
PKG = os.path.dirname(HERE)
WIN = sys.platform == "win32"


def cli_cmd():
    if WIN:
        return [os.path.join(PKG, "bin", "oneocr_cli.exe")]
    return [os.path.join(PKG, "oneocr")]  # the wrapper sets ONEOCR_ORT_LIB to the library in lib/


def run_cli(model, images, extra=()):
    cmd = cli_cmd() + list(extra) + [model] + images
    t = time.time()
    p = subprocess.run(cmd, capture_output=True)
    out = {}
    for line in p.stdout.decode("utf-8", "replace").splitlines():
        line = line.strip()
        if line.startswith("{"):
            r = json.loads(line)
            out[os.path.basename(r["image"])] = r
    return out, p.returncode, p.stderr.decode("utf-8", "replace")[-2000:], time.time() - t


def flat_box(b):
    return [v for p in (b or []) for v in (p if isinstance(p, (list, tuple)) else [p])]


def compare(exp, got):
    """PASS / DRIFT / DIFF / ERROR and the largest differences."""
    if "error" in exp or "error" in got:
        same = exp.get("error") == got.get("error")
        return ("PASS" if same else "ERROR" if "error" in got else "DIFF"), {"expected": exp.get("error"),
                                                                             "got": got.get("error")}
    e, g = exp["result"], got["result"]
    te, tg = [l["text"] for l in e["lines"]], [l["text"] for l in g["lines"]]
    if te != tg:
        return "DIFF", {"expected": te, "got": tg}
    box = conf = 0.0
    for le, lg in zip(e["lines"], g["lines"]):
        box = max([box] + [abs(a - b) for a, b in zip(flat_box(le.get("box")), flat_box(lg.get("box")))])
        for we, wg in zip(le.get("words", []), lg.get("words", [])):
            if we["text"] != wg["text"]:
                return "DIFF", {"expected_word": we["text"], "got_word": wg["text"]}
            box = max([box] + [abs(a - b) for a, b in zip(flat_box(we.get("box")), flat_box(wg.get("box")))])
            if we.get("conf") is not None and wg.get("conf") is not None:
                conf = max(conf, abs(we["conf"] - wg["conf"]))
    ang = abs(((e.get("angle") or 0) - (g.get("angle") or 0) + 180) % 360 - 180)
    ok = box <= 2.0 and conf <= 0.02 and ang <= 0.5
    return ("PASS" if ok else "DRIFT"), {"max_box_px": round(box, 3), "max_conf": round(conf, 5),
                                         "angle_deg": round(ang, 3)}


def main(argv):
    if not argv or argv[0].startswith("-"):
        print(__doc__)
        return 2
    model = os.path.abspath(argv[0])
    exp = json.load(open(os.path.join(HERE, "expected.json"), encoding="utf-8"))
    imgs = sorted(os.path.join(HERE, "images", f) for f in os.listdir(os.path.join(HERE, "images"))
                  if not f.endswith(".ppm"))
    rep = {"platform": {"system": platform.system(), "machine": platform.machine(), "release": platform.release(),
                        "python": platform.python_version()},
           "expected_from": exp.get("made_with"), "checks": [], "images": {}}
    bad = 0
    for mode, extra in (("default", []), ("accents", ["--accents"]), ("best", ["--best"])):
        got, rc, err, secs = run_cli(model, imgs, extra)
        rep["checks"].append({"check": f"oneocr_cli {mode}", "exit": rc, "seconds": round(secs, 2),
                              "stderr": err if rc else ""})
        if rc != 0 and not got:
            print(f"oneocr_cli ({mode}) failed, exit {rc}:\n{err}")
            bad += 1
            continue
        for name, e in sorted(exp[mode].items()):
            g = got.get(name, {"error": "no output"})
            verdict, detail = compare(e, g)
            rep["images"][f"{mode}/{name}"] = {"verdict": verdict, **detail}
            bad += verdict in ("DIFF", "ERROR")
            print(f"{verdict:5s} {mode:8s} {name}  {detail if verdict != 'PASS' else ''}")
    # the Python binding (C API)
    sys.path.insert(0, os.path.join(PKG, "sdk", "python"))
    try:
        from oneocr import OneOCR, OneOCRError
        ppm = open(os.path.join(HERE, "images", "en_small_line.ppm"), "rb").read()
        hdr = ppm.split(b"\n", 3)
        w, h = (int(v) for v in hdr[1].split())
        rgb = hdr[3]
        with OneOCR(model) as o:
            runs = [json.dumps(o.run(rgb, w, h), sort_keys=True) for _ in range(3)]
            stable = len(set(runs)) == 1
            text = [l["text"] for l in json.loads(runs[0])["lines"]]
            want = [l["text"] for l in exp["default"]["en_small_line.png"]["result"]["lines"]]
            try:
                o.run(bytes(30 * 30 * 3), 30, 30)
                small = "no error (expected one: below the 50 px limit)"
            except OneOCRError as e:
                small = "ok: " + str(e)
        try:
            OneOCR(os.path.join(HERE, "no_such_model_dir"))
            missing = "no error (expected one)"
        except OneOCRError as e:
            missing = "ok: " + str(e)
        sdk_ok = stable and text == want and small.startswith("ok") and missing.startswith("ok")
        rep["checks"].append({"check": "python binding", "ok": sdk_ok, "stable_3_runs": stable, "text": text,
                              "expected": want, "small_image": small, "missing_model": missing})
        print(f"{'PASS' if sdk_ok else 'FAIL'}  python binding: 3 runs stable={stable}, text={text}, "
              f"small image -> {small}, missing model -> {missing}")
        bad += not sdk_ok
    except Exception as e:  # noqa: BLE001
        rep["checks"].append({"check": "python binding", "ok": False, "error": repr(e)})
        print(f"FAIL  python binding: {e!r}")
        bad += 1
    rep["result"] = "FAIL" if bad else "PASS"
    with open(os.path.join(HERE, "selftest_report.json"), "w", encoding="utf-8") as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    n = sum(1 for v in rep["images"].values() if v["verdict"] == "DRIFT")
    print(f"\n{rep['result']}: {len(rep['images'])} image checks ({n} with numerical drift), "
          f"report: {os.path.join(HERE, 'selftest_report.json')}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
