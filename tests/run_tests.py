#!/usr/bin/env python3
"""End-to-end conversion tests.

Builds the native test harness, regenerates the fixtures, converts every DXF and
verifies the resulting GDSII with gdstk inside the build container.

    python3 tests/run_tests.py
"""
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TESTS = os.path.join(ROOT, "tests")
OUT = os.path.join(TESTS, "out")
FIX = os.path.join(TESTS, "fixtures")
BIN = "/tmp/tc_conv"
CONTAINER = "dxf2gds-build"

SRC = ["src/dxf.cpp", "src/geom.cpp", "src/gds.cpp", "src/plat.cpp", "src/convert.cpp",
       "tests/test_convert.cpp"]

fails = []
checks = 0


def sh(cmd, **kw):
    return subprocess.run(cmd, shell=isinstance(cmd, str), capture_output=True, text=True, **kw)


def check(cond, msg):
    global checks
    checks += 1
    if not cond:
        fails.append(msg)
        print("  FAIL:", msg)


def close(a, b, rel=2e-3):
    return abs(a - b) <= max(abs(b) * rel, 1.0)


def build():
    cmd = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Wno-unused-parameter"]
    cmd += [os.path.join(ROOT, s) for s in SRC]
    cmd += ["-o", BIN]
    r = sh(cmd)
    if r.returncode != 0:
        print(r.stderr[-4000:])
        sys.exit("native build failed")


def gdstk_summary(gds):
    r = sh(["podman", "exec", CONTAINER, "python3", "/work/tests/check_gds.py",
            "/work/" + os.path.relpath(gds, ROOT)])
    if r.returncode != 0:
        print(r.stdout, r.stderr)
        return {"error": "gdstk failed"}
    return json.loads(r.stdout)


def convert(dxf, gds, extra=()):
    r = sh([BIN, dxf, gds] + list(extra))
    return r.returncode, r.stdout


def main():
    os.makedirs(OUT, exist_ok=True)
    build()
    for gen in ("make_sample.py", "make_edge.py"):
        r = sh(["/usr/bin/python3",
                os.path.join(TESTS, gen)], cwd=TESTS)
        if r.returncode != 0:
            print(r.stdout, r.stderr)
            sys.exit("fixture generation failed: " + gen)

    exp = json.load(open(os.path.join(FIX, "expected.json")))

    for name, e in sorted(exp.items()):
        dxf = os.path.join(FIX, name)
        gds = os.path.join(OUT, name.replace(".dxf", ".gds"))
        rc, log = convert(dxf, gds)
        print("%-24s rc=%d" % (name, rc))
        check(rc == 0, "%s: converter exit %d\n%s" % (name, rc, log))
        if rc != 0:
            continue
        s = gdstk_summary(gds)
        if "error" in s:
            check(False, "%s: %s" % (name, s["error"]))
            continue
        total = sum(s["area_by_layer"].values())

        if "bbox" in e:
            b = s.get("bbox", [0, 0, 0, 0])
            ok = all(close(b[i], e["bbox"][i], 5e-3) for i in range(4))
            check(ok, "%s: bbox %s != %s" % (name, b, e["bbox"]))
        if "area" in e:
            check(close(total, e["area"]), "%s: area %.1f != %.1f" % (name, total, e["area"]))
        if "min_area" in e:
            check(total >= e["min_area"], "%s: area %.1f < %.1f" % (name, total, e["min_area"]))
        if e.get("reflect"):
            check(any(r["x_refl"] for r in s["refs"]), "%s: expected a reflected SREF %s"
                  % (name, s["refs"]))
        if "rotation" in e:
            rots = [r["rotation"] for r in s["refs"]]
            check(any(abs((rr - e["rotation"] + 180) % 360 - 180) < 1e-6 for rr in rots),
                  "%s: expected rotation %s, got %s" % (name, e["rotation"], rots))
        if "closed_polys" in e:
            check(s["polys"] >= e["closed_polys"], "%s: no closed polygon" % name)
        if "path_widths" in e:
            got = s["path_widths"]
            for w in e["path_widths"]:
                check(any(abs(g - w) <= max(0.5, w * 1e-3) for g in got),
                      "%s: path width %s missing (got %s)" % (name, w, got))
        if "labels" in e:
            for lab in e["labels"]:
                check(lab in s["labels"], "%s: label %r missing (got %s)" % (name, lab, s["labels"]))
        if "min_refs" in e:
            check(len(s["refs"]) >= e["min_refs"], "%s: refs %d" % (name, len(s["refs"])))
        if "min_polys" in e:
            check(s["polys"] >= e["min_polys"], "%s: polys %d < %d"
                  % (name, s["polys"], e["min_polys"]))
        print("    polys=%d paths=%d refs=%d area=%.3g bbox=%s"
              % (s["polys"], s["paths"], len(s["refs"]), total, s.get("bbox")))

    # --- sample: detailed checks -----------------------------------------
    gds = os.path.join(OUT, "sample.gds")
    rc, log = convert(os.path.join(TESTS, "sample.dxf"), gds)
    check(rc == 0, "sample: converter exit %d" % rc)
    s = gdstk_summary(gds)
    check(len(s["refs"]) == 5, "sample: expected 5 SREFs, got %d" % len(s["refs"]))
    check(close(sum(s["area_by_layer"].values()), 889696861.1, 1e-3),
          "sample: total area %s" % s["area_by_layer"])
    check(s["polys"] == 11, "sample: expected 11 polygons, got %d" % s["polys"])
    check(len(s["labels"]) == 7, "sample: expected 7 labels, got %d" % len(s["labels"]))
    check(s["path_widths"] == [0.1], "sample: path widths %s" % s["path_widths"])
    ref0 = s["refs"][0]
    check(abs(ref0["rotation"] - 30.0) < 1e-6 and abs(ref0["mag"] - 2.0) < 1e-9,
          "sample: first ref transform %s" % ref0)

    # --- options: unit override + db unit --------------------------------
    rc, log = convert(os.path.join(TESTS, "sample.dxf"), gds, ["0.005", "0.2", "0.02"])
    check(rc == 0, "options run failed")
    s5 = gdstk_summary(gds)
    check(abs(s5["precision"] - 5e-9) < 1e-12, "db unit 0.005 not applied: %s" % s5["precision"])
    check(s5["path_widths"] == [0.2], "path width option not applied: %s" % s5["path_widths"])

    print("\n%d checks, %d failures" % (checks, len(fails)))
    if fails:
        for f in fails:
            print(" -", f)
        return 1
    print("ALL TESTS PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
