#!/usr/bin/env python3
"""Dumps a JSON summary of a GDSII file using gdstk (independent reader).

    podman exec dxf2gds-build python3 /work/tests/check_gds.py <file.gds>
"""
import json
import sys

import gdstk
import numpy as np


def poly_area(pts):
    x = pts[:, 0]
    y = pts[:, 1]
    return 0.5 * abs(np.dot(x, np.roll(y, -1)) - np.dot(y, np.roll(x, -1)))


def main(path):
    lib = gdstk.read_gds(path)
    top = next((c for c in lib.cells if c.name == "TOP"), None)
    if top is None:
        print(json.dumps({"error": "no TOP cell", "cells": [c.name for c in lib.cells]}))
        return 1
    out = {
        "cells": [c.name for c in lib.cells],
        "unit": lib.unit,
        "precision": lib.precision,
        "lib": lib.name,
    }
    out["refs"] = [
        {
            "cell": r.cell.name,
            "origin": [float(r.origin[0]), float(r.origin[1])],
            "rotation": round(float(r.rotation) * 180.0 / np.pi, 6),
            "mag": float(r.magnification),
            "x_refl": bool(r.x_reflection),
        }
        for r in top.references
    ]
    flat = top.copy("FLAT")
    flat.flatten()
    areas = {}
    counts = {}
    for p in flat.polygons:
        k = "L%d" % p.layer
        areas[k] = areas.get(k, 0.0) + float(poly_area(p.points))
        counts[k] = counts.get(k, 0) + 1
    out["area_by_layer"] = {k: round(v, 3) for k, v in areas.items()}
    out["polys_by_layer"] = counts
    out["polys"] = len(flat.polygons)
    out["paths"] = len(flat.paths)
    out["path_widths"] = sorted({round(float(w), 3) for p in flat.paths for w in np.ravel(p.widths())})
    out["labels"] = [l.text for l in flat.labels]
    if flat.polygons:
        bb = flat.bounding_box()
        out["bbox"] = [round(float(bb[0][0]), 3), round(float(bb[0][1]), 3),
                       round(float(bb[1][0]), 3), round(float(bb[1][1]), 3)]
    print(json.dumps(out, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
