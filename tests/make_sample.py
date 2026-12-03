#!/usr/bin/env python3
"""Generates DXF fixtures for the converter tests (R12-style ASCII DXF)."""
import json
import math
import os

OUT = os.path.dirname(os.path.abspath(__file__))


class Dxf:
    def __init__(self, insunits=4):
        self.ent = []
        self.blocks = []
        self.layers = ["M1", "M2", "7"]
        self.insunits = insunits

    # --- low level ---
    @staticmethod
    def _pairs(pairs):
        return "".join("%s\n%s\n" % (c, v) for c, v in pairs)

    def add(self, pairs):
        self.ent.append(pairs)

    def line(self, layer, x0, y0, x1, y1):
        self.add(self._pairs([(0, "LINE"), (8, layer), (10, x0), (20, y0), (11, x1), (21, y1)]))

    def lwpoly(self, layer, pts, closed=True, bulges=None):
        p = [(0, "LWPOLYLINE"), (8, layer), (90, len(pts)), (70, 1 if closed else 0)]
        for i, (x, y) in enumerate(pts):
            p += [(10, x), (20, y)]
            if bulges and i < len(bulges) and bulges[i]:
                p.append((42, bulges[i]))
        self.add(self._pairs(p))

    def circle(self, layer, x, y, r):
        self.add(self._pairs([(0, "CIRCLE"), (8, layer), (10, x), (20, y), (40, r)]))

    def arc(self, layer, x, y, r, a0, a1):
        self.add(self._pairs([(0, "ARC"), (8, layer), (10, x), (20, y), (40, r),
                              (50, a0), (51, a1)]))

    def ellipse(self, layer, x, y, mx, my, ratio, p0=0.0, p1=2 * math.pi):
        self.add(self._pairs([(0, "ELLIPSE"), (8, layer), (10, x), (20, y), (11, mx),
                              (21, my), (40, ratio), (41, p0), (42, p1)]))

    def spline(self, layer, ctrl, degree=3, closed=False):
        n = len(ctrl)
        knots = [0.0] * (degree + 1) + list(range(1, n - degree)) + [float(n - degree)] * (degree + 1)
        flags = 8 | (1 if closed else 0)
        p = [(0, "SPLINE"), (8, layer), (70, flags), (71, degree), (72, len(knots)), (73, n),
             (74, 0)]
        p += [(40, k) for k in knots]
        for (x, y) in ctrl:
            p += [(10, x), (20, y)]
        self.add(self._pairs(p))

    def text(self, layer, x, y, h, s):
        self.add(self._pairs([(0, "TEXT"), (8, layer), (10, x), (20, y), (40, h), (1, s)]))

    def solid(self, layer, pts):
        p = [(0, "SOLID"), (8, layer)]
        codes = [10, 11, 12, 13]
        for i, (x, y) in enumerate(pts):
            p += [(codes[i], x), (codes[i] + 10, y)]
        self.add(self._pairs(p))

    def insert(self, layer, block, x, y, sx=1.0, sy=1.0, rot=0.0, cols=1, rows=1,
               cs=0.0, rs=0.0):
        p = [(0, "INSERT"), (8, layer), (2, block), (10, x), (20, y)]
        if sx != 1.0:
            p.append((41, sx))
        if sy != 1.0:
            p.append((42, sy))
        if rot:
            p.append((50, rot))
        if cols > 1 or rows > 1:
            p += [(70, cols), (71, rows), (44, cs), (45, rs)]
        self.add(self._pairs(p))

    def block(self, name, ents, base=(0.0, 0.0)):
        body = "".join(ents)
        self.blocks.append(self._pairs([(0, "BLOCK"), (8, "0"), (2, name), (70, 0),
                                        (10, base[0]), (20, base[1]), (30, 0)]) + body +
                           self._pairs([(0, "ENDBLK"), (8, "0")]))

    # --- writer ---
    def save(self, path):
        head = self._pairs([(0, "SECTION"), (2, "HEADER"),
                            (9, "$INSUNITS"), (70, self.insunits),
                            (9, "$MEASUREMENT"), (70, 1),
                            (9, "$EXTMIN"), (10, 0.0), (20, 0.0), (30, 0.0),
                            (9, "$EXTMAX"), (10, 110.0), (20, 60.0), (30, 0.0),
                            (0, "ENDSEC")])
        tables = [(0, "TABLE"), (2, "LAYER"), (70, len(self.layers))]
        for name in self.layers:
            tables += [(0, "LAYER"), (2, name), (70, 0), (62, 7), (6, "CONTINUOUS")]
        tables += [(0, "ENDTAB")]
        txt = head
        txt += self._pairs([(0, "SECTION"), (2, "TABLES")] + tables + [(0, "ENDSEC")])
        txt += self._pairs([(0, "SECTION"), (2, "BLOCKS")])
        txt += "".join(self.blocks)
        txt += self._pairs([(0, "ENDSEC")])
        txt += self._pairs([(0, "SECTION"), (2, "ENTITIES")]) + "".join(self.ent)
        txt += self._pairs([(0, "ENDSEC")])
        txt += self._pairs([(0, "EOF")])
        with open(path, "w", encoding="utf-8", newline="\r\n") as f:
            f.write(txt)
        return path


def main():
    d = Dxf(insunits=4)  # millimetres

    # 1. line on M1
    d.line("M1", 0, 0, 100, 0)
    # 2. closed LWPOLYLINE with a bulge (stadium shape), area checked below
    d.lwpoly("M1", [(0, 10), (20, 10), (20, 20), (0, 20)], closed=True,
             bulges=[0.0, 0.0, 0.0, 0.0])
    # 3. closed LWPOLYLINE with one半 arc on the bottom edge
    d.lwpoly("M1", [(30, 10), (50, 10), (50, 20), (30, 20)], closed=True,
             bulges=[1.0, 0.0, 0.0, 0.0])
    # 4. circle, layer "7" keeps its number
    d.circle("7", 70, 15, 5)
    # 5. arc on M2
    d.arc("M2", 70, 40, 8, 30, 150)
    # 6. full ellipse on M2
    d.ellipse("M2", 95, 15, 10, 0, 0.5)
    # 7. spline on M1
    d.spline("M1", [(10, 45), (25, 58), (40, 35), (55, 55), (70, 40), (85, 58)])
    # 8. block + references
    pad_rect = Dxf(4)
    pad_rect.lwpoly("M1", [(0, 0), (4, 0), (4, 2), (0, 2)], closed=True)
    pad_rect.text("M2", 0, 0, 0.4, "PAD")
    d.block("PAD", pad_rect.ent)
    d.insert("M1", "PAD", 5, 30, sx=2, sy=2, rot=30)          # uniform -> SREF
    d.insert("M1", "PAD", 60, 30, sx=3, sy=1, rot=0)          # non-uniform -> baked
    d.insert("M1", "PAD", 90, 45, sx=1, sy=1, cols=2, rows=2, cs=6, rs=4)  # array -> 4 SREF
    # 9. text
    d.text("M2", 10, 55, 2.5, "DXF2GDS")
    # 10. solid quad
    d.solid("M1", [(0, 30), (3, 30), (0, 33), (3, 33)])

    path = d.save(os.path.join(OUT, "sample.dxf"))

    # Expected values (mm -> um, factor 1000).
    rect_area = 20.0 * 10.0
    arc_area = math.pi * 10.0 * 10.0 / 2.0
    exp = {
        "unit_mm": 1.0,
        "rect_area_um2": rect_area * 1e6,
        "bulge_area_um2": (rect_area + arc_area) * 1e6,
        "circle_area_um2": math.pi * 25.0 * 1e6,
        "pad_area_um2": 8.0 * 1e6,
        "bbox_mm": [0.0, 0.0, 105.0, 60.0],
    }
    with open(os.path.join(OUT, "expected.json"), "w") as f:
        json.dump(exp, f, indent=2)
    print("wrote", path)


if __name__ == "__main__":
    main()
