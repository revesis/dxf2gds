#!/usr/bin/env python3
"""Independent verification of the generated GDSII using gdstk.

Run inside the build container (gdstk is installed there):
    podman exec dxf2gds-build python3 /work/tests/verify_gds.py /work/tests/out/sample.gds
"""
import json
import math
import sys

import gdstk
import numpy as np


def poly_area(pts):
    x = pts[:, 0]
    y = pts[:, 1]
    return 0.5 * abs(np.dot(x, np.roll(y, -1)) - np.dot(y, np.roll(x, -1)))


def main(path):
    lib = gdstk.read_gds(path)
    out = {"lib_name": lib.name, "unit": lib.unit, "precision": lib.precision,
           "cells": [c.name for c in lib.cells]}
    top = [c for c in lib.cells if c.name == "TOP"]
    if not top:
        print(json.dumps({"error": "no TOP cell"}))
        return 1
    top = top[0]

    refs = []
    for r in top.references:
        refs.append({"cell": r.cell.name, "origin": [float(r.origin[0]), float(r.origin[1])],
                     "rotation": float(r.rotation), "mag": float(r.magnification),
                     "x_refl": bool(r.x_reflection)})
    out["refs"] = refs

    flat = top.copy("FLAT")
    flat.flatten()
    areas = {}
    counts = {}
    for p in flat.polygons:
        key = "L%d/D%d" % (p.layer, p.datatype)
        areas[key] = areas.get(key, 0.0) + float(poly_area(p.points))
        counts[key] = counts.get(key, 0) + 1
    out["areas_um2"] = areas
    out["poly_counts"] = counts
    out["paths"] = len(flat.paths)
    out["path_vertices"] = sum(len(p.spine()) for p in flat.paths)
    out["labels"] = [l.text for l in flat.labels]
    out["path_widths"] = sorted({round(float(w), 4) for p in flat.paths for w in np.ravel(p.widths())})
    bbox = flat.bounding_box()
    out["bbox_um"] = [float(bbox[0][0]), float(bbox[0][1]), float(bbox[1][0]), float(bbox[1][1])]
    out["sub_cells"] = [{"name": c.name, "polys": len(c.polygons), "paths": len(c.paths),
                         "labels": [l.text for l in c.labels]}
                        for c in lib.cells if c.name != "TOP"]
    print(json.dumps(out, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
