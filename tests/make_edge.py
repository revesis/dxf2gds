#!/usr/bin/env python3
"""Generates edge-case DXF fixtures for the converter test suite."""
import json
import math
import os

from make_sample import Dxf

OUT = os.path.dirname(os.path.abspath(__file__))
FIX = os.path.join(OUT, "fixtures")


class D2(Dxf):
    def polyline(self, layer, pts, bulges=None, closed=False, width=0.0):
        p = [(0, "POLYLINE"), (8, layer), (66, 1), (70, 1 if closed else 0),
             (40, width), (41, width)]
        body = self._pairs(p)
        for i, (x, y) in enumerate(pts):
            v = [(0, "VERTEX"), (8, layer), (10, x), (20, y), (30, 0.0)]
            if bulges and i < len(bulges) and bulges[i]:
                v.append((42, bulges[i]))
            body += self._pairs(v)
        body += self._pairs([(0, "SEQEND"), (8, layer)])
        self.ent.append(body)

    def mtext(self, layer, x, y, h, s):
        p = [(0, "MTEXT"), (8, layer), (10, x), (20, y), (40, h), (71, 1)]
        # split into two chunks like real MTEXT does for long strings
        half = len(s) // 2
        p += [(3, s[:half]), (1, s[half:])]
        self.add(self._pairs(p))


def mk(name, insunits=4):
    d = D2(insunits)
    d.layers = ["A", "B"]
    return d


def main():
    os.makedirs(FIX, exist_ok=True)
    exp = {}

    # --- 1. inch units: 1 x 1 inch square --------------------------------
    d = mk("inch", insunits=1)
    d.lwpoly("A", [(0, 0), (1, 0), (1, 1), (0, 1)], True)
    d.save(os.path.join(FIX, "units_inch.dxf"))
    exp["units_inch.dxf"] = {"bbox": [0, 0, 25400, 25400], "area": 25400.0 ** 2}

    # --- 2. unitless: 10 x 10 (assumed mm) -------------------------------
    d = mk("unitless", insunits=0)
    d.lwpoly("A", [(0, 0), (10, 0), (10, 10), (0, 10)], True)
    d.save(os.path.join(FIX, "unitless.dxf"))
    exp["unitless.dxf"] = {"bbox": [0, 0, 10000, 10000], "area": 1e8}

    # --- 3. mirrored insert ----------------------------------------------
    d = mk("mirror")
    blk = D2(4)
    blk.lwpoly("A", [(0, 0), (4, 0), (0, 2)], True)
    d.block("TRI", blk.ent)
    d.insert("A", "TRI", 10, 10, sx=-1, sy=1, rot=0)
    d.save(os.path.join(FIX, "mirror.dxf"))
    exp["mirror.dxf"] = {"bbox": [6000, 10000, 10000, 12000], "area": 4e6, "reflect": True}

    # --- 4. closed spline ------------------------------------------------
    d = mk("spline_close")
    ctrl = [(0, 0), (10, 0), (10, 10), (0, 10), (0, 0), (0, 0)]
    d.spline("A", ctrl, degree=3, closed=True)
    d.save(os.path.join(FIX, "spline_closed.dxf"))
    exp["spline_closed.dxf"] = {"min_area": 1.0e7, "closed_polys": 1}

    # --- 5. old style POLYLINE with bulge + width -------------------------
    d = mk("poly")
    d.polyline("A", [(0, 0), (20, 0), (20, 10)], bulges=[0, 0, 0], closed=False, width=0.5)
    d.polyline("B", [(0, 20), (10, 20), (10, 30)], bulges=[0, 1.0, 0], closed=False, width=0)
    d.arc("B", 30, 20, 5, 0, 90)
    d.save(os.path.join(FIX, "polyline_width.dxf"))
    exp["polyline_width.dxf"] = {"path_widths": [0.1, 500.0], "min_vertices": 4}

    # --- 6. nested blocks -------------------------------------------------
    d = mk("nested")
    inner = D2(4)
    inner.lwpoly("A", [(0, 0), (2, 0), (2, 2), (0, 2)], True)
    d.block("INNER", inner.ent)
    mid = D2(4)
    mid.insert("A", "INNER", 5, 0, sx=1, sy=1, rot=45)
    mid.line("B", 0, 0, 0, 5)
    d.block("MID", mid.ent)
    d.insert("A", "MID", 10, 10, sx=2, sy=2, rot=0)
    d.save(os.path.join(FIX, "nested.dxf"))
    # area: 2x2=4mm2 at 45 deg inside, scaled 2x -> 16 mm2
    exp["nested.dxf"] = {"area": 16e6, "min_refs": 1}

    # --- 6b. negative bulge (arc bulging inwards) -------------------------
    d = mk("bulge_neg")
    d.lwpoly("A", [(0, 0), (20, 0), (20, 10), (0, 10)], closed=True, bulges=[0, 0, -1.0, 0])
    d.save(os.path.join(FIX, "bulge_neg.dxf"))
    exp["bulge_neg.dxf"] = {"area": (200.0 - math.pi * 100.0 / 2.0) * 1e6}

    # --- 6c. mirrored + rotated insert ------------------------------------
    d = mk("mirror_rot")
    blk = D2(4)
    blk.lwpoly("A", [(0, 0), (4, 0), (0, 2)], True)
    d.block("TRI2", blk.ent)
    d.insert("A", "TRI2", 10, 10, sx=-1, sy=1, rot=30)
    d.save(os.path.join(FIX, "mirror_rot.dxf"))
    exp["mirror_rot.dxf"] = {"area": 4e6, "reflect": True, "rotation": 210.0}

    # --- 7. text ----------------------------------------------------------
    d = mk("text")
    d.text("A", 0, 0, 2.5, "PLAIN TEXT")
    d.mtext("B", 0, 10, 3.0, "MULTI\\PLINECONTENT")
    d.save(os.path.join(FIX, "text.dxf"))
    exp["text.dxf"] = {"labels": ["PLAIN TEXT", "MULTI LINECONTENT"]}

    # --- 8. many entities (performance / size) ----------------------------
    d = mk("big")
    n = 0
    for i in range(40):
        for j in range(40):
            d.circle("A", i * 5.0, j * 5.0, 0.8)
            n += 1
    for i in range(200):
        d.lwpoly("B", [(i * 0.5, -5), (i * 0.5 + 2, -5), (i * 0.5 + 2, -3), (i * 0.5, -3)], True)
        n += 1
    d.save(os.path.join(FIX, "big.dxf"))
    exp["big.dxf"] = {"min_polys": n, "bbox_hint": [0, -5000, 200, 196000]}

    with open(os.path.join(FIX, "expected.json"), "w") as f:
        json.dump(exp, f, indent=1)
    print("fixtures:", sorted(os.listdir(FIX)))


if __name__ == "__main__":
    main()
