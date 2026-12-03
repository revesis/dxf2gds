// test_convert.cpp - native (Linux) harness used to exercise the converter
// without the Windows GUI. Not part of the shipped application.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../src/convert.h"
#include "../src/dxf.h"

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: test_convert <in.dxf> <out.gds> [dbUnitUm] [pathWidthUm] [tolUm]\n");
        return 2;
    }
    dxf::Doc doc;
    std::string err;
    if (!doc.load(argv[1], &err)) {
        std::printf("LOAD FAIL: %s\n", err.c_str());
        return 1;
    }
    std::printf("units=%d ents=%zu blocks=%zu layers=%zu\n", doc.insUnits, doc.ents.size(),
                doc.blocks.size(), doc.layerNames.size());

    conv::Options o;
    if (argc > 3) o.dbUnitUm = std::atof(argv[3]);
    if (argc > 4) o.pathWidthUm = std::atof(argv[4]);
    if (argc > 5) o.tolUm = std::atof(argv[5]);

    conv::Result r;
    if (!conv::convert(doc, o, argv[2], r)) {
        std::printf("CONVERT FAIL: %s\n", r.error.c_str());
        return 1;
    }
    std::printf(
        "OK boundaries=%d paths=%d texts=%d refs=%d baked=%d skipped=%d unsupported=%d cells=%d\n",
        r.stats.boundaries, r.stats.paths, r.stats.texts, r.stats.refs, r.stats.bakedRefs,
        r.stats.skipped, r.stats.unsupported, r.cells);
    std::printf("unit=%.6f um/unit  bbox=%.4f %.4f %.4f %.4f  preview=%zu\n", r.unitFactorUm, r.minX,
                r.minY, r.maxX, r.maxY, r.preview.size());
    for (const auto& l : r.log) std::printf("log: %s\n", l.c_str());
    return 0;
}
