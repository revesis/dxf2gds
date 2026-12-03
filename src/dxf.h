// dxf.h - minimal DXF (ASCII) reader for the entities needed by a DXF -> GDSII
// converter. Only the R12/R13/R14/2000+ entity subset that carries 2D geometry
// is handled; everything else is reported as "unsupported" by the caller.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dxf {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

enum class EType {
    Unknown,
    Line,
    Point,
    Circle,
    Arc,
    Ellipse,
    LwPolyline,
    Polyline,
    Spline,
    Text,
    MText,
    Insert,
    Solid,   // SOLID / TRACE
    Face,    // 3DFACE
    Leader,
};

struct Entity {
    EType type = EType::Unknown;
    std::string typeName;  // raw DXF entity name, used for reporting
    std::string layer;     // layer name (empty -> "0")

    // LINE / POINT / TEXT insertion point
    Vec2 p0, p1;
    // CIRCLE / ARC / ELLIPSE
    Vec2 center;
    double radius = 0.0;
    double a0 = 0.0, a1 = 0.0;          // ARC angles, degrees, CCW
    Vec2 majorAxis;                      // ELLIPSE major axis vector
    double ratio = 1.0;                  // ELLIPSE minor/major
    double pStart = 0.0;                 // ELLIPSE param range (radians)
    double pEnd = 6.283185307179586;

    // LWPOLYLINE / POLYLINE / SPLINE / SOLID
    std::vector<Vec2> pts;
    std::vector<double> bulges;          // per-vertex bulge (LWPOLYLINE/POLYLINE)
    bool closed = false;
    double width = 0.0;                  // constant width, drawing units

    // SPLINE
    int degree = 3;
    bool rational = false;
    bool periodic = false;
    std::vector<double> knots;
    std::vector<double> weights;

    // TEXT / MTEXT
    std::string text;
    double height = 2.5;
    double rot = 0.0;
    int hjust = 0;                       // 0 left, 1 center, 2 right
    int vjust = 0;                       // 0 baseline, 2 middle, 3 top
    Vec2 alignPt;                        // second alignment point (11/21)

    // INSERT / DIMENSION (treated as a block reference)
    std::string block;
    Vec2 insPt;
    double sx = 1.0, sy = 1.0, srot = 0.0;
    int cols = 1, rows = 1;
    double colSpacing = 0.0, rowSpacing = 0.0;
};

struct Block {
    std::string name;
    Vec2 base;
    std::vector<Entity> ents;
};

struct Doc {
    int insUnits = 0;            // $INSUNITS, 0 = unitless
    bool hasExtents = false;
    Vec2 extMin, extMax;
    std::vector<std::string> layerNames;   // from TABLES/LAYER, file order
    std::vector<Block> blocks;
    std::vector<Entity> ents;              // ENTITIES section
    std::vector<std::string> warnings;

    bool load(const std::string& path, std::string* err);
    const Block* findBlock(const std::string& name) const;
};

// Millimetres per drawing unit for a $INSUNITS value. 0 is returned for
// "unitless", which the caller resolves with its own default.
double mmPerUnit(int insUnits);
const char* unitName(int insUnits);

}  // namespace dxf
