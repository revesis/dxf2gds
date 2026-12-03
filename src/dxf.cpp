// dxf.cpp - ASCII DXF reader implementation.
#include "dxf.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>

#include "plat.h"

namespace dxf {
namespace {

constexpr double kPi = 3.14159265358979323846;

struct Pair {
    int code = 0;
    std::string val;
};

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

double toNum(const std::string& s) {
    if (s.empty()) return 0.0;
    return std::strtod(s.c_str(), nullptr);
}

int toInt(const std::string& s) {
    if (s.empty()) return 0;
    return (int)std::strtol(s.c_str(), nullptr, 10);
}

// Line oriented group-code reader with one-pair pushback.
class Reader {
public:
    explicit Reader(const std::string& data) : d_(data), pos_(0) {}

    bool next(Pair& out) {
        if (!pb_.empty()) {
            out = pb_.front();
            pb_.pop_front();
            return true;
        }
        std::string a, b;
        if (!line(a) || !line(b)) return false;
        out.code = toInt(a);
        out.val = b;
        return true;
    }

    void push(const Pair& p) { pb_.push_front(p); }

private:
    bool line(std::string& s) {
        if (pos_ >= d_.size()) return false;
        size_t start = pos_;
        if (start == 0 && d_.size() >= 3 && (unsigned char)d_[0] == 0xEF &&
            (unsigned char)d_[1] == 0xBB && (unsigned char)d_[2] == 0xBF) {
            start = 3;
        }
        size_t e = d_.find('\n', start);
        if (e == std::string::npos) e = d_.size();
        pos_ = e + 1;
        s.assign(d_, start, e - start);
        while (!s.empty() && ((unsigned char)s.back() == '\r' || (unsigned char)s.back() == '\n')) {
            s.pop_back();
        }
        return true;
    }

    const std::string& d_;
    size_t pos_;
    std::deque<Pair> pb_;
};

EType mapType(const std::string& t) {
    if (t == "LINE") return EType::Line;
    if (t == "POINT") return EType::Point;
    if (t == "CIRCLE") return EType::Circle;
    if (t == "ARC") return EType::Arc;
    if (t == "ELLIPSE") return EType::Ellipse;
    if (t == "LWPOLYLINE") return EType::LwPolyline;
    if (t == "POLYLINE") return EType::Polyline;
    if (t == "SPLINE") return EType::Spline;
    if (t == "TEXT") return EType::Text;
    if (t == "MTEXT") return EType::MText;
    if (t == "INSERT") return EType::Insert;
    if (t == "DIMENSION") return EType::Insert;
    if (t == "SOLID" || t == "TRACE") return EType::Solid;
    if (t == "3DFACE") return EType::Face;
    if (t == "LEADER") return EType::Leader;
    return EType::Unknown;
}

// Reads group pairs of one entity up to (but excluding) the next 0 pair.
void readGroups(Reader& rd, std::vector<Pair>& g) {
    g.clear();
    Pair p;
    while (rd.next(p)) {
        if (p.code == 0) {
            rd.push(p);
            return;
        }
        g.push_back(p);
    }
}

struct Ctx {
    Doc* doc = nullptr;
    Reader* rd = nullptr;
    std::vector<Pair> g;
};

void fillEntity(Entity& e, const std::vector<Pair>& g) {
    // Vertex collection for LWPOLYLINE needs to know the last vertex index.
    auto addVertex = [&e](double x, double y) {
        e.pts.push_back(Vec2{x, y});
        e.bulges.resize(e.pts.size(), 0.0);
    };

    for (size_t i = 0; i < g.size(); ++i) {
        const Pair& p = g[i];
        switch (p.code) {
            case 8: e.layer = trim(p.val); break;
            case 6: break;
            case 62: break;
            case 370: break;
            default: break;
        }
    }

    const std::string& t = e.typeName;

    if (t == "LINE") {
        for (const Pair& p : g) {
            if (p.code == 10) e.p0.x = toNum(p.val);
            else if (p.code == 20) e.p0.y = toNum(p.val);
            else if (p.code == 11) e.p1.x = toNum(p.val);
            else if (p.code == 21) e.p1.y = toNum(p.val);
        }
        e.pts = {e.p0, e.p1};
    } else if (t == "POINT") {
        for (const Pair& p : g) {
            if (p.code == 10) e.p0.x = toNum(p.val);
            else if (p.code == 20) e.p0.y = toNum(p.val);
        }
    } else if (t == "CIRCLE" || t == "ARC") {
        for (const Pair& p : g) {
            if (p.code == 10) e.center.x = toNum(p.val);
            else if (p.code == 20) e.center.y = toNum(p.val);
            else if (p.code == 40) e.radius = toNum(p.val);
            else if (p.code == 50) e.a0 = toNum(p.val);
            else if (p.code == 51) e.a1 = toNum(p.val);
        }
        if (t == "CIRCLE") {
            e.a0 = 0.0;
            e.a1 = 360.0;
        }
    } else if (t == "ELLIPSE") {
        for (const Pair& p : g) {
            if (p.code == 10) e.center.x = toNum(p.val);
            else if (p.code == 20) e.center.y = toNum(p.val);
            else if (p.code == 11) e.majorAxis.x = toNum(p.val);
            else if (p.code == 21) e.majorAxis.y = toNum(p.val);
            else if (p.code == 40) e.ratio = toNum(p.val);
            else if (p.code == 41) e.pStart = toNum(p.val);
            else if (p.code == 42) e.pEnd = toNum(p.val);
        }
        if (e.pEnd <= e.pStart + 1e-12) e.pEnd = e.pStart + 2.0 * kPi;
    } else if (t == "LWPOLYLINE") {
        for (const Pair& p : g) {
            if (p.code == 70) e.closed = (toInt(p.val) & 1) != 0;
            else if (p.code == 43) e.width = toNum(p.val);
            else if (p.code == 10) addVertex(toNum(p.val), 0.0);
            else if (p.code == 20) {
                if (!e.pts.empty()) e.pts.back().y = toNum(p.val);
            } else if (p.code == 42) {
                if (!e.bulges.empty()) e.bulges.back() = toNum(p.val);
            }
        }
        e.bulges.resize(e.pts.size(), 0.0);
    } else if (t == "POLYLINE") {
        for (const Pair& p : g) {
            if (p.code == 70) e.closed = (toInt(p.val) & 1) != 0;
            else if (p.code == 40) e.width = std::max(e.width, toNum(p.val));
            else if (p.code == 41) e.width = std::max(e.width, toNum(p.val));
        }
        e.bulges.clear();
    } else if (t == "VERTEX") {
        for (const Pair& p : g) {
            if (p.code == 10) addVertex(toNum(p.val), 0.0);
            else if (p.code == 20) { if (!e.pts.empty()) e.pts.back().y = toNum(p.val); }
            else if (p.code == 42) { if (!e.bulges.empty()) e.bulges.back() = toNum(p.val); }
            else if (p.code == 40 || p.code == 41) e.width = std::max(e.width, toNum(p.val));
        }
    } else if (t == "SPLINE") {
        int nKnots = 0, nCtrl = 0;
        for (const Pair& p : g) {
            if (p.code == 70) {
                int f = toInt(p.val);
                e.closed = (f & 1) != 0;
                e.periodic = (f & 2) != 0;
                e.rational = (f & 4) != 0;
            } else if (p.code == 71) e.degree = toInt(p.val);
            else if (p.code == 72) nKnots = toInt(p.val);
            else if (p.code == 73) nCtrl = toInt(p.val);
            else if (p.code == 40) e.knots.push_back(toNum(p.val));
            else if (p.code == 41) e.weights.push_back(toNum(p.val));
            else if (p.code == 10) e.pts.push_back(Vec2{toNum(p.val), 0.0});
            else if (p.code == 20) { if (!e.pts.empty()) e.pts.back().y = toNum(p.val); }
        }
        (void)nKnots;
        (void)nCtrl;
        if (e.degree < 1) e.degree = 3;
        if (e.pts.size() < (size_t)e.degree + 1) e.type = EType::Unknown;
        if (!e.rational) e.weights.clear();
    } else if (t == "TEXT") {
        for (const Pair& p : g) {
            if (p.code == 10) e.p0.x = toNum(p.val);
            else if (p.code == 20) e.p0.y = toNum(p.val);
            else if (p.code == 11) e.alignPt.x = toNum(p.val);
            else if (p.code == 21) e.alignPt.y = toNum(p.val);
            else if (p.code == 40) e.height = toNum(p.val);
            else if (p.code == 50) e.rot = toNum(p.val);
            else if (p.code == 72) e.hjust = toInt(p.val);
            else if (p.code == 73) e.vjust = toInt(p.val);
            else if (p.code == 1) e.text += p.val;
        }
        if (e.hjust != 0 || e.vjust != 0) e.p0 = e.alignPt;
    } else if (t == "MTEXT") {
        for (const Pair& p : g) {
            if (p.code == 10) e.p0.x = toNum(p.val);
            else if (p.code == 20) e.p0.y = toNum(p.val);
            else if (p.code == 40) e.height = toNum(p.val);
            else if (p.code == 50) e.rot = toNum(p.val);
            else if (p.code == 71) e.vjust = toInt(p.val);
            else if (p.code == 1 || p.code == 3) e.text += p.val;  // 3 = chunks, 1 = last
        }
    } else if (t == "INSERT") {
        for (const Pair& p : g) {
            if (p.code == 2) e.block = trim(p.val);
            else if (p.code == 10) e.insPt.x = toNum(p.val);
            else if (p.code == 20) e.insPt.y = toNum(p.val);
            else if (p.code == 41) { if (p.val.size()) e.sx = toNum(p.val); }
            else if (p.code == 42) { if (p.val.size()) e.sy = toNum(p.val); }
            else if (p.code == 50) e.srot = toNum(p.val);
            else if (p.code == 70) e.cols = std::max(1, toInt(p.val));
            else if (p.code == 71) e.rows = std::max(1, toInt(p.val));
            else if (p.code == 44) e.colSpacing = toNum(p.val);
            else if (p.code == 45) e.rowSpacing = toNum(p.val);
        }
    } else if (t == "DIMENSION") {
        for (const Pair& p : g) {
            if (p.code == 2) e.block = trim(p.val);
            else if (p.code == 10) e.insPt.x = toNum(p.val);
            else if (p.code == 20) e.insPt.y = toNum(p.val);
        }
        e.sx = e.sy = 1.0;
        e.srot = 0.0;
    } else if (t == "SOLID" || t == "TRACE" || t == "3DFACE") {
        Vec2 a, b, c, d;
        for (const Pair& p : g) {
            if (p.code == 10) a.x = toNum(p.val);
            else if (p.code == 20) a.y = toNum(p.val);
            else if (p.code == 11) b.x = toNum(p.val);
            else if (p.code == 21) b.y = toNum(p.val);
            else if (p.code == 12) c.x = toNum(p.val);
            else if (p.code == 22) c.y = toNum(p.val);
            else if (p.code == 13) d.x = toNum(p.val);
            else if (p.code == 23) d.y = toNum(p.val);
        }
        // SOLID vertex order is 1,2,4,3 (zig-zag).
        e.pts = {a, b, d, c};
        if (std::fabs(d.x - c.x) < 1e-12 && std::fabs(d.y - c.y) < 1e-12) e.pts.pop_back();
        e.closed = true;
    } else if (t == "LEADER") {
        for (const Pair& p : g) {
            if (p.code == 10) e.pts.push_back(Vec2{toNum(p.val), 0.0});
            else if (p.code == 20) { if (!e.pts.empty()) e.pts.back().y = toNum(p.val); }
        }
    }

    if (e.layer.empty()) e.layer = "0";
}

}  // namespace

double mmPerUnit(int insUnits) {
    switch (insUnits) {
        case 1: return 25.4;            // inch
        case 2: return 304.8;           // foot
        case 3: return 1609344.0;       // mile
        case 4: return 1.0;             // millimetre
        case 5: return 10.0;            // centimetre
        case 6: return 1000.0;          // metre
        case 7: return 1.0e6;           // kilometre
        case 8: return 25.4e-6;         // microinch
        case 9: return 0.0254;          // mil
        case 10: return 914.4;          // yard
        case 11: return 1.0e-7;         // angstrom
        case 12: return 1.0e-6;         // nanometre
        case 13: return 1.0e-3;         // micrometre
        case 14: return 100.0;          // decimetre
        case 15: return 10000.0;        // decametre
        case 16: return 100000.0;       // hectometre
        case 17: return 1.0e9;          // gigametre
        default: return 0.0;            // unitless / unknown
    }
}

const char* unitName(int insUnits) {
    switch (insUnits) {
        case 1: return "inch";
        case 2: return "foot";
        case 3: return "mile";
        case 4: return "mm";
        case 5: return "cm";
        case 6: return "m";
        case 7: return "km";
        case 8: return "microinch";
        case 9: return "mil";
        case 10: return "yard";
        case 11: return "angstrom";
        case 12: return "nm";
        case 13: return "um";
        case 14: return "dm";
        default: return "unitless";
    }
}

namespace {

class Parser {
public:
    Parser(Doc& d, Reader& r) : doc_(d), rd_(r) {}

    bool run() {
        Pair p;
        while (rd_.next(p)) {
            if (p.code != 0) continue;
            std::string v = trim(p.val);
            if (v == "EOF") return true;
            if (v == "SECTION") {
                Pair s;
                if (!rd_.next(s)) return true;
                std::string name = trim(s.val);
                if (name == "HEADER") parseHeader();
                else if (name == "TABLES") parseTables();
                else if (name == "BLOCKS") parseBlocks();
                else if (name == "ENTITIES") parseEntities(doc_.ents, {"ENDSEC"});
                else skipSection();
            } else if (v == "ENDSEC") {
                continue;
            }
        }
        return true;
    }

private:
    void skipSection() {
        Pair p;
        while (rd_.next(p)) {
            if (p.code == 0 && trim(p.val) == "ENDSEC") return;
        }
    }

    void parseHeader() {
        Pair p;
        std::string var;
        double ex[3] = {0, 0, 0}, ax[3] = {0, 0, 0};
        int extIdx = -1, extMaxIdx = -1;
        while (rd_.next(p)) {
            if (p.code == 0) {
                rd_.push(p);
                break;
            }
            if (p.code == 9) {
                var = trim(p.val);
                extIdx = extMaxIdx = -1;
                continue;
            }
            if (var == "$INSUNITS" && p.code == 70) {
                doc_.insUnits = toInt(p.val);
            } else if (var == "$EXTMIN") {
                if (p.code == 10) { extIdx = 0; ex[0] = toNum(p.val); }
                else if (p.code == 20) { extIdx = 1; ex[1] = toNum(p.val); }
                else if (p.code == 30) { extIdx = 2; ex[2] = toNum(p.val); }
            } else if (var == "$EXTMAX") {
                if (p.code == 10) { extMaxIdx = 0; ax[0] = toNum(p.val); }
                else if (p.code == 20) { extMaxIdx = 1; ax[1] = toNum(p.val); }
                else if (p.code == 30) { extMaxIdx = 2; ax[2] = toNum(p.val); }
            }
        }
        if (extIdx >= 0 && extMaxIdx >= 0) {
            doc_.hasExtents = true;
            doc_.extMin = Vec2{ex[0], ex[1]};
            doc_.extMax = Vec2{ax[0], ax[1]};
        }
    }

    void parseTables() {
        Pair p;
        bool inLayerTable = false;
        while (rd_.next(p)) {
            if (p.code != 0) continue;
            std::string v = trim(p.val);
            if (v == "ENDSEC") return;
            if (v == "TABLE") {
                Pair t;
                if (!rd_.next(t)) return;
                inLayerTable = (trim(t.val) == "LAYER");
            } else if (v == "LAYER") {
                std::vector<Pair> g;
                readGroups(rd_, g);
                if (!inLayerTable) continue;
                for (const Pair& q : g) {
                    if (q.code == 2) {
                        std::string name = trim(q.val);
                        if (std::find(doc_.layerNames.begin(), doc_.layerNames.end(), name) ==
                            doc_.layerNames.end()) {
                            doc_.layerNames.push_back(name);
                        }
                        break;
                    }
                }
            }
        }
    }

    void parseBlocks() {
        while (true) {
            Pair p;
            if (!rd_.next(p)) return;
            if (p.code != 0) continue;
            std::string v = trim(p.val);
            if (v == "ENDSEC") return;
            if (v == "BLOCK") {
                Block b;
                std::vector<Pair> g;
                readGroups(rd_, g);
                for (const Pair& q : g) {
                    if (q.code == 2) b.name = trim(q.val);
                    else if (q.code == 10) b.base.x = toNum(q.val);
                    else if (q.code == 20) b.base.y = toNum(q.val);
                }
                std::string stop = parseEntities(b.ents, {"ENDBLK", "ENDSEC"});
                doc_.blocks.push_back(b);
                if (stop == "ENDSEC") return;
            } else if (v == "ENDBLK") {
                std::vector<Pair> g;
                readGroups(rd_, g);
            } else {
                // Stray entity at block level: read and drop.
                std::vector<Pair> g;
                readGroups(rd_, g);
            }
        }
    }

    // Reads entities until one of `stops` is consumed. Returns that keyword.
    std::string parseEntities(std::vector<Entity>& out, std::initializer_list<const char*> stops) {
        Entity* pending = nullptr;
        while (true) {
            Pair p;
            if (!rd_.next(p)) return "";
            if (p.code != 0) continue;
            std::string v = trim(p.val);

            bool isStop = false;
            for (const char* s : stops) {
                if (v == s) isStop = true;
            }
            if (isStop) return v;

            std::vector<Pair> g;
            readGroups(rd_, g);

            if (v == "VERTEX") {
                if (pending) {
                    Entity vert;
                    vert.typeName = "VERTEX";
                    fillEntity(vert, g);
                    for (size_t i = 0; i < vert.pts.size(); ++i) {
                        pending->pts.push_back(vert.pts[i]);
                        pending->bulges.push_back(i < vert.bulges.size() ? vert.bulges[i] : 0.0);
                    }
                    if (vert.width > 0.0) pending->width = std::max(pending->width, vert.width);
                }
                continue;
            }
            if (v == "SEQEND") {
                pending = nullptr;
                continue;
            }

            Entity e;
            e.typeName = v;
            e.type = mapType(v);
            fillEntity(e, g);
            out.push_back(e);
            if (e.type == EType::Polyline && !e.periodic) {
                pending = &out.back();
            } else {
                pending = nullptr;
            }
            if (e.type == EType::Unknown) {
                if (doc_.warnings.size() < 200) {
                    doc_.warnings.push_back("unsupported entity: " + v);
                }
            }
        }
    }

    Doc& doc_;
    Reader& rd_;
};

}  // namespace

bool Doc::load(const std::string& path, std::string* err) {
    std::FILE* f = platOpen(path, "rb");
    if (!f) {
        if (err) *err = "cannot open file";
        return false;
    }
    std::string data;
    {
        char buf[1 << 16];
        size_t n = 0;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
    }
    std::fclose(f);
    if (data.size() < 4) {
        if (err) *err = "file is empty";
        return false;
    }
    // Reject binary DXF (AutoCAD binary signature "AutoCAD Binary DXF").
    if (data.find("AutoCAD Binary DXF") != std::string::npos && data.size() > 22 &&
        (unsigned char)data[22] == 0x1A) {
        if (err) *err = "binary DXF is not supported (save as ASCII DXF)";
        return false;
    }
    Reader rd(data);
    Parser p(*this, rd);
    if (!p.run()) {
        if (err) *err = "parse aborted";
        return false;
    }
    if (ents.empty() && blocks.empty()) {
        if (err) *err = "no entities found (is this a DXF drawing?)";
        return false;
    }
    return true;
}

const Block* Doc::findBlock(const std::string& name) const {
    for (const Block& b : blocks) {
        if (b.name == name) return &b;
    }
    return nullptr;
}

}  // namespace dxf
