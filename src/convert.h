// convert.h - DXF document -> GDSII conversion (units, layers, flattening).
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "dxf.h"

namespace conv {

enum UnitMode {
    UNIT_AUTO = 0,   // use $INSUNITS
    UNIT_UM = 1,     // drawing unit is a micrometre
    UNIT_MM = 2,     // drawing unit is a millimetre
    UNIT_MIL = 3,    // drawing unit is 1/1000 inch
    UNIT_INCH = 4,
    UNIT_COUNT
};

const char* unitModeName(int mode);

struct LayerOverride {
    std::string name;
    int layer = 0;
    int datatype = 0;
};

struct Options {
    double dbUnitUm = 0.001;     // GDS database unit
    double pathWidthUm = 0.10;   // width for open paths without a defined width
    double tolUm = 0.05;         // chord tolerance for arcs / splines
    int unitMode = UNIT_AUTO;
    bool emitText = true;
    double unitlessMm = 1.0;     // assumed size of a drawing unit when $INSUNITS = 0
    bool dryRun = false;         // build the preview only, do not write a file
    std::vector<LayerOverride> layerOverrides;  // user edits, applied after the auto map
};

struct LayerMapping {
    std::string name;
    int layer = 0;
    int datatype = 0;
    int count = 0;  // entities on this layer
};

struct PreviewPath {
    std::vector<dxf::Vec2> pts;
    bool closed = false;
    double widthUm = 0.0;
    int layer = 0;
};

struct Stats {
    int boundaries = 0;
    int paths = 0;
    int texts = 0;
    int refs = 0;
    int bakedRefs = 0;
    int skipped = 0;
    int unsupported = 0;
    long long points = 0;
};

struct Result {
    bool ok = false;
    std::string error;
    std::vector<std::string> log;
    std::vector<LayerMapping> layers;
    std::vector<PreviewPath> preview;
    size_t previewPoints = 0;
    bool previewTruncated = false;
    Stats stats;
    double minX = 0, minY = 0, maxX = 0, maxY = 0;
    bool hasBBox = false;
    int cells = 0;
    double unitFactorUm = 1.0;
    std::string unitText;
};

// Micrometres per drawing unit for the given document/options.
double unitFactorUm(const dxf::Doc& doc, const Options& o, std::string* note);

// Layer name -> (layer, datatype). Numeric names keep their number; the rest
// are numbered sequentially with "0" pinned to layer 0.
void buildLayerMap(const dxf::Doc& doc, std::vector<LayerMapping>& out);

bool convert(const dxf::Doc& doc, const Options& o, const std::string& outPath, Result& res);

}  // namespace conv
