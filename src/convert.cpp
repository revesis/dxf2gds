// convert.cpp - DXF -> GDSII conversion.
#include "convert.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>

#include "gds.h"
#include "geom.h"

namespace conv {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Affine transform: x' = a*x + b*y + e, y' = c*x + d*y + f
struct Xform {
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
};

dxf::Vec2 apply(const Xform& m, dxf::Vec2 p) {
    return dxf::Vec2{m.a * p.x + m.b * p.y + m.e, m.c * p.x + m.d * p.y + m.f};
}

Xform compose(const Xform& m, const Xform& n) {  // apply n first, then m
    Xform r;
    r.a = m.a * n.a + m.b * n.c;
    r.b = m.a * n.b + m.b * n.d;
    r.c = m.c * n.a + m.d * n.c;
    r.d = m.c * n.b + m.d * n.d;
    r.e = m.a * n.e + m.b * n.f + m.e;
    r.f = m.c * n.e + m.d * n.f + m.f;
    return r;
}

Xform makeInsertXform(const dxf::Entity& e) {
    double r = e.srot * kPi / 180.0;
    double cs = std::cos(r), sn = std::sin(r);
    Xform m;
    m.a = cs * e.sx;
    m.b = -sn * e.sy;
    m.c = sn * e.sx;
    m.d = cs * e.sy;
    m.e = e.insPt.x;
    m.f = e.insPt.y;
    return m;
}

// Largest singular value: how much the transform can stretch geometry.
double xformScale(const Xform& m) {
    double s1 = m.a * m.a + m.c * m.c;
    double s2 = m.b * m.b + m.d * m.d;
    double s3 = m.a * m.b + m.c * m.d;
    double tr = s1 + s2;
    double det = std::max(0.0, s1 * s2 - s3 * s3);
    return std::sqrt(std::max(tr * 0.5 + std::sqrt(det), 1e-24));
}

std::string asciiOnly(const std::string& s, bool* dropped) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 32 && c < 127) out.push_back((char)c);
        else if (c >= 128) { if (dropped) *dropped = true; }
        else if (c == '\t') out.push_back(' ');
        else if (c == '\n' || c == '\r') out.push_back(' ');
    }
    return out;
}

std::string cleanMText(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\' && i + 1 < s.size()) {
            char n = s[i + 1];
            if (n == 'P' || n == 'p' || n == 'X' || n == 'x' || n == '~') {
                out.push_back(' ');
                ++i;
                continue;
            }
            if (n == '\\' || n == '{' || n == '}') {
                out.push_back(n);
                ++i;
                continue;
            }
            size_t semi = s.find(';', i + 2);
            if (semi != std::string::npos) {
                i = semi;
                continue;
            }
            ++i;
            continue;
        }
        if (c == '{' || c == '}') continue;
        out.push_back(c);
    }
    return out;
}

struct Shape {
    std::vector<dxf::Vec2> pts;  // micrometres
    bool closed = false;
    double widthUm = 0.0;
    bool text = false;
    std::string str;
    dxf::Vec2 pos;
    double heightUm = 0.0;
    double rotDeg = 0.0;
    int layer = 0;
};

class Converter {
public:
    Converter(const dxf::Doc& d, const Options& o, Result& r)
        : doc_(d), opt_(o), res_(r), uf_(1.0) {}

    bool run(const std::string& outPath);

private:
    void log(const std::string& s) {
        if (res_.log.size() < 400) res_.log.push_back(s);
    }
    void buildCells();
    void emitAllCells(gds::Writer& w);
    void walk(const std::vector<dxf::Entity>& ents, const Xform& xf, int depth, gds::Writer* w,
              bool baking);
    void handleInsert(const dxf::Entity& e, const Xform& xf, int depth, gds::Writer* w,
                      bool baking);
    void extract(const dxf::Entity& e, const Xform& xf, int depth, std::vector<Shape>& out);
    void emitShape(const Shape& s, gds::Writer* w);
    bool emitBoundary(const std::vector<dxf::Vec2>& pts, int layer, int dt);
    bool emitPath(const std::vector<dxf::Vec2>& pts, int layer, int dt, double widthUm);

    gds::Writer* writer_ = nullptr;

    int layerOf(const std::string& name) const {
        auto it = layerNum_.find(name);
        return it == layerNum_.end() ? 0 : it->second.first;
    }
    int datatypeOf(const std::string& name) const {
        auto it = layerNum_.find(name);
        return it == layerNum_.end() ? 0 : it->second.second;
    }

    const dxf::Doc& doc_;
    const Options& opt_;
    Result& res_;
    double uf_ = 1.0;  // micrometres per drawing unit

    std::map<std::string, std::pair<int, int>> layerNum_;
    std::map<std::string, std::string> block2cell_;
    std::map<std::string, int> skippedByType_;
    std::unordered_map<std::string, int> stopCount_;
    std::vector<std::string> stopMsg_;
    bool countPreview_ = false;
    bool countOnly_ = false;
    size_t previewStride_ = 1;
    size_t previewShapeCount_ = 0;
    size_t previewPointCount_ = 0;
    bool asciiDropped_ = false;
    bool nonAsciiWarned_ = false;
};

}  // namespace

double unitFactorUm(const dxf::Doc& doc, const Options& o, std::string* note) {
    double f = 0.0;
    switch (o.unitMode) {
        case UNIT_UM: f = 1.0; break;
        case UNIT_MM: f = 1000.0; break;
        case UNIT_MIL: f = 25.4; break;
        case UNIT_INCH: f = 25400.0; break;
        default: {
            double mm = dxf::mmPerUnit(doc.insUnits);
            if (mm > 0.0) {
                f = mm * 1000.0;
                if (note) {
                    char b[160];
                    std::snprintf(b, sizeof(b), "auto: $INSUNITS=%d (%s) -> 1 unit = %g um",
                                  doc.insUnits, dxf::unitName(doc.insUnits), f);
                    *note = b;
                }
            } else {
                f = o.unitlessMm * 1000.0;
                if (note) {
                    char b[160];
                    std::snprintf(b, sizeof(b),
                                  "auto: drawing is unitless -> 1 unit = %g mm (assumed)", o.unitlessMm);
                    *note = b;
                }
            }
            break;
        }
    }
    if (note && note->empty()) {
        char b[160];
        std::snprintf(b, sizeof(b), "override: 1 unit = %g um", f);
        *note = b;
    }
    return f;
}

const char* unitModeName(int mode) {
    switch (mode) {
        case UNIT_AUTO: return "AUTO";
        case UNIT_UM: return "MICRON";
        case UNIT_MM: return "MM";
        case UNIT_MIL: return "MIL";
        case UNIT_INCH: return "INCH";
        default: return "?";
    }
}

namespace {
bool onlyDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}
}  // namespace

void buildLayerMap(const dxf::Doc& doc, std::vector<LayerMapping>& out) {
    out.clear();
    std::vector<std::string> names;
    auto add = [&names](const std::string& n) {
        if (n.empty()) return;
        if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
    };
    add("0");
    for (const std::string& n : doc.layerNames) add(n);
    for (const dxf::Entity& e : doc.ents) add(e.layer);
    for (const dxf::Block& b : doc.blocks) {
        for (const dxf::Entity& e : b.ents) add(e.layer);
    }

    std::set<int> used;
    for (const std::string& n : names) {
        if (onlyDigits(n)) {
            long v = std::strtol(n.c_str(), nullptr, 10);
            if (v >= 0 && v <= 65535) used.insert((int)v);
        }
    }
    if (names.size() > 1) used.insert(0);

    int next = 1;
    for (const std::string& n : names) {
        LayerMapping m;
        m.name = n;
        if (onlyDigits(n)) {
            long v = std::strtol(n.c_str(), nullptr, 10);
            m.layer = (v >= 0 && v <= 65535) ? (int)v : 0;
        } else if (n == "0") {
            m.layer = 0;
        } else {
            while (used.count(next)) ++next;
            m.layer = next;
            used.insert(next);
            ++next;
        }
        m.datatype = 0;
        out.push_back(m);
    }
    for (const dxf::Entity& e : doc.ents) {
        for (LayerMapping& m : out) {
            if (m.name == e.layer) { ++m.count; break; }
        }
    }
    for (const dxf::Block& b : doc.blocks) {
        for (const dxf::Entity& e : b.ents) {
            for (LayerMapping& m : out) {
                if (m.name == e.layer) { ++m.count; break; }
            }
        }
    }
}

void Converter::buildCells() {
    std::set<std::string> used{"TOP"};
    for (const dxf::Block& b : doc_.blocks) {
        std::string s;
        for (unsigned char c : b.name) {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                c == '_' || c == '$') {
                s.push_back((char)c);
            } else {
                s.push_back('_');
            }
        }
        if (s.empty()) s = "BLK";
        if (s.size() > 26) s.resize(26);
        std::string base = s;
        int k = 2;
        while (used.count(s)) {
            s = base + "_" + std::to_string(k++);
        }
        used.insert(s);
        block2cell_[b.name] = s;
    }
}

// Depth-first so that referenced cells are written before the cells using them.
void Converter::emitAllCells(gds::Writer& w) {
    std::set<std::string> done;
    std::set<std::string> busy;

    struct Walker {
        Converter* self;
        gds::Writer* w;
        std::set<std::string>* done;
        std::set<std::string>* busy;

        void visitBlock(const std::string& name) {
            if (done->count(name) || busy->count(name)) return;
            const dxf::Block* b = self->doc_.findBlock(name);
            if (!b) return;
            busy->insert(name);
            for (const dxf::Entity& e : b->ents) {
                if (e.type == dxf::EType::Insert && !e.block.empty()) visitBlock(e.block);
            }
            busy->erase(name);
            done->insert(name);
            w->beginStruct(self->block2cell_[name]);
            self->walk(b->ents, Xform(), 0, w, false);
            w->endStruct();
            self->res_.cells++;
        }
    } walker{this, &w, &done, &busy};

    for (const dxf::Entity& e : doc_.ents) {
        if (e.type == dxf::EType::Insert && !e.block.empty()) walker.visitBlock(e.block);
    }
    // Unreferenced blocks are still converted so that nothing is silently lost.
    for (const dxf::Block& b : doc_.blocks) {
        if (!done.count(b.name)) walker.visitBlock(b.name);
    }
}

void Converter::handleInsert(const dxf::Entity& e, const Xform& xf, int depth, gds::Writer* w,
                             bool baking) {
    if (depth > 16) {
        ++res_.stats.unsupported;
        log("insert nesting too deep, skipped: " + e.block);
        return;
    }
    const dxf::Block* blk = doc_.findBlock(e.block);
    auto cellIt = block2cell_.find(e.block);
    if (!blk || cellIt == block2cell_.end()) {
        ++res_.stats.unsupported;
        if (stopCount_["missing block"]++ < 6) log("missing block definition: " + e.block);
        return;
    }
    double ax = std::fabs(e.sx), ay = std::fabs(e.sy);
    bool uniform = std::fabs(ax - ay) <= 1e-9 * std::max(1.0, std::max(ax, ay));
    int cols = std::max(1, e.cols), rows = std::max(1, e.rows);

    if (!w || baking || !uniform) {
        if (w && !uniform) {
            ++res_.stats.bakedRefs;
            if (stopCount_["nonuniform"]++ < 6) {
                log("non-uniform insert baked into geometry: " + e.block);
            }
        }
        Xform base = makeInsertXform(e);
        Xform lin = base;  // rotation * scale only, no translation
        lin.e = lin.f = 0.0;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                if (countPreview_ && !w && countOnly_) {
                    if (uniform) ++res_.stats.refs;
                    else ++res_.stats.bakedRefs;
                }
                dxf::Vec2 off = apply(lin, dxf::Vec2{c * e.colSpacing, r * e.rowSpacing});
                Xform x = base;
                x.e += off.x;
                x.f += off.y;
                walk(blk->ents, compose(xf, x), depth + 1, w, true);
            }
        }
        return;
    }

    bool reflect = (e.sx < 0.0) != (e.sy < 0.0);
    double mag = ax > 0.0 ? ax : 1.0;
    double angle = e.srot + (reflect ? 180.0 : 0.0);
    Xform lin = makeInsertXform(e);
    lin.e = lin.f = 0.0;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            dxf::Vec2 off = apply(lin, dxf::Vec2{c * e.colSpacing, r * e.rowSpacing});
            dxf::Vec2 p = apply(xf, dxf::Vec2{e.insPt.x + off.x, e.insPt.y + off.y});
            w->sref(cellIt->second, w->toDb(p.x * uf_), w->toDb(p.y * uf_), mag, angle, reflect);
            ++res_.stats.refs;
        }
    }
}

void Converter::extract(const dxf::Entity& e, const Xform& xf, int depth, std::vector<Shape>& out) {
    (void)depth;
    double scale = xformScale(xf);
    double tolLocal = opt_.tolUm / std::max(1e-9, uf_ * scale);
    if (tolLocal <= 0) tolLocal = 1e-6;

    auto pushPoly = [&](std::vector<dxf::Vec2>& local, bool closed, double widthLocal) {
        if (local.size() < 2) return;
        Shape s;
        s.closed = closed;
        s.widthUm = widthLocal * uf_;
        s.layer = layerOf(e.layer);
        s.pts.reserve(local.size());
        for (const dxf::Vec2& p : local) {
            dxf::Vec2 q = apply(xf, p);
            s.pts.push_back(dxf::Vec2{q.x * uf_, q.y * uf_});
        }
        out.push_back(std::move(s));
    };

    switch (e.type) {
        case dxf::EType::Line: {
            std::vector<dxf::Vec2> local{e.p0, e.p1};
            pushPoly(local, false, e.width);
            break;
        }
        case dxf::EType::Circle: {
            if (e.radius <= 0.0) { ++res_.stats.skipped; break; }
            int n = geom::arcSegments(e.radius, 2.0 * kPi, tolLocal);
            std::vector<dxf::Vec2> local;
            local.reserve(n);
            for (int i = 0; i < n; ++i) {
                double a = 2.0 * kPi * (double)i / (double)n;
                local.push_back(dxf::Vec2{e.center.x + e.radius * std::cos(a),
                                          e.center.y + e.radius * std::sin(a)});
            }
            pushPoly(local, true, 0.0);
            break;
        }
        case dxf::EType::Arc: {
            if (e.radius <= 0.0) { ++res_.stats.skipped; break; }
            double a0 = e.a0 * kPi / 180.0;
            double a1 = e.a1 * kPi / 180.0;
            double sweep = a1 - a0;
            while (sweep <= 0.0) sweep += 2.0 * kPi;
            std::vector<dxf::Vec2> local;
            local.push_back(dxf::Vec2{e.center.x + e.radius * std::cos(a0),
                                      e.center.y + e.radius * std::sin(a0)});
            bool full = sweep >= 2.0 * kPi - 1e-9;
            if (full) {
                int n = geom::arcSegments(e.radius, 2.0 * kPi, tolLocal);
                local.clear();
                for (int i = 0; i < n; ++i) {
                    double a = a0 + 2.0 * kPi * (double)i / (double)n;
                    local.push_back(dxf::Vec2{e.center.x + e.radius * std::cos(a),
                                              e.center.y + e.radius * std::sin(a)});
                }
                pushPoly(local, true, 0.0);
            } else {
                geom::appendArc(local, e.center, e.radius, a0, sweep, tolLocal);
                pushPoly(local, false, e.width);
            }
            break;
        }
        case dxf::EType::Ellipse: {
            std::vector<dxf::Vec2> local;
            geom::flattenEllipse(e.center, e.majorAxis, e.ratio, e.pStart, e.pEnd, tolLocal, local);
            bool full = std::fabs(e.pEnd - e.pStart) >= 2.0 * kPi - 1e-9;
            if (full && local.size() > 1) {
                // flattenEllipse returns the closing point as well.
                if (std::fabs(local.front().x - local.back().x) < 1e-12 &&
                    std::fabs(local.front().y - local.back().y) < 1e-12) {
                    local.pop_back();
                }
            }
            pushPoly(local, full, e.width);
            break;
        }
        case dxf::EType::LwPolyline:
        case dxf::EType::Polyline: {
            std::vector<dxf::Vec2> local;
            geom::flattenPolyline(e.pts, e.bulges, e.closed, tolLocal, local);
            if (e.closed && local.size() > 1) local.pop_back();  // ring without duplicate
            pushPoly(local, e.closed, e.width);
            break;
        }
        case dxf::EType::Spline: {
            std::vector<dxf::Vec2> local;
            bool closed = e.closed || e.periodic;
            geom::flattenSpline(e.pts, e.knots, e.weights, e.degree, closed, tolLocal, local);
            if (closed && local.size() > 1) local.pop_back();
            pushPoly(local, closed, e.width);
            break;
        }
        case dxf::EType::Solid:
        case dxf::EType::Face: {
            std::vector<dxf::Vec2> local = e.pts;
            pushPoly(local, true, 0.0);
            break;
        }
        case dxf::EType::Leader: {
            std::vector<dxf::Vec2> local = e.pts;
            pushPoly(local, false, 0.0);
            break;
        }
        case dxf::EType::Text:
        case dxf::EType::MText: {
            if (!opt_.emitText) { ++res_.stats.skipped; break; }
            std::string raw = (e.type == dxf::EType::MText) ? cleanMText(e.text) : e.text;
            bool dropped = false;
            std::string s = asciiOnly(raw, &dropped);
            if (dropped) {
                asciiDropped_ = true;
                if (!nonAsciiWarned_) {
                    nonAsciiWarned_ = true;
                    log("non-ASCII text dropped (GDSII text is ASCII only)");
                }
            }
            // Trim
            size_t a = s.find_first_not_of(' ');
            size_t b = s.find_last_not_of(' ');
            if (a == std::string::npos) { ++res_.stats.skipped; break; }
            s = s.substr(a, b - a + 1);
            if (s.empty()) { ++res_.stats.skipped; break; }
            Shape t;
            t.text = true;
            t.str = s;
            dxf::Vec2 tp = apply(xf, e.p0);
            t.pos = dxf::Vec2{tp.x * uf_, tp.y * uf_};
            t.heightUm = std::max(1e-6, e.height * uf_ * scale);
            double rot = e.rot + std::atan2(xf.c, xf.a) * 180.0 / kPi;
            while (rot < 0) rot += 360.0;
            while (rot >= 360.0) rot -= 360.0;
            t.rotDeg = rot;
            t.layer = layerOf(e.layer);
            out.push_back(std::move(t));
            break;
        }
        case dxf::EType::Point:
            ++res_.stats.skipped;
            break;
        case dxf::EType::Insert:
            break;
        default: {
            ++res_.stats.unsupported;
            ++skippedByType_[e.typeName];
            break;
        }
    }
}

bool Converter::emitBoundary(const std::vector<dxf::Vec2>& ptsIn, int layer, int dt) {
    double db = opt_.dbUnitUm;
    std::vector<dxf::Vec2> pts = ptsIn;
    geom::simplifyRing(pts, db * 0.25);
    if (pts.size() < 3) {
        ++res_.stats.skipped;
        return false;
    }
    geom::orientCCW(pts);

    std::vector<int64_t> xy;
    xy.reserve(pts.size() * 2 + 2);
    double dbAreaLimit = db * db * 0.5;
    if (std::fabs(geom::polygonArea(pts)) < dbAreaLimit) {
        ++res_.stats.skipped;
        return false;
    }
    int64_t lastX = 0, lastY = 0;
    bool first = true;
    for (const dxf::Vec2& p : pts) {
        int64_t x = (int64_t)std::llround(p.x / db);
        int64_t y = (int64_t)std::llround(p.y / db);
        if (!first && x == lastX && y == lastY) continue;
        xy.push_back(x);
        xy.push_back(y);
        lastX = x;
        lastY = y;
        first = false;
    }
    if (xy.size() < 6) {
        ++res_.stats.skipped;
        return false;
    }
    // Close the ring explicitly.
    if (xy[0] != xy[xy.size() - 2] || xy[1] != xy[xy.size() - 1]) {
        xy.push_back(xy[0]);
        xy.push_back(xy[1]);
    }
    // Keep the XY record inside the 65535-byte record limit.
    const size_t kMaxPts = 8000;
    size_t n = xy.size() / 2;
    if (n > kMaxPts) {
        std::vector<int64_t> thin;
        size_t stride = (n + kMaxPts - 1) / kMaxPts;
        for (size_t i = 0; i < n; i += stride) {
            thin.push_back(xy[i * 2]);
            thin.push_back(xy[i * 2 + 1]);
        }
        thin.push_back(thin[0]);
        thin.push_back(thin[1]);
        xy.swap(thin);
        if (stopCount_["densify"]++ < 3) {
            log("polygon decimated to fit the GDSII point limit (layer " + std::to_string(layer) + ")");
        }
    }
    res_.stats.boundaries++;
    res_.stats.points += (long long)xy.size() / 2;
    writer_->boundary(layer, dt, xy);
    return true;
}

bool Converter::emitPath(const std::vector<dxf::Vec2>& ptsIn, int layer, int dt, double widthUm) {
    double db = opt_.dbUnitUm;
    std::vector<dxf::Vec2> pts = ptsIn;
    geom::simplifyRing(pts, db * 0.25);
    if (pts.size() < 2) {
        ++res_.stats.skipped;
        return false;
    }
    std::vector<int64_t> xy;
    xy.reserve(pts.size() * 2);
    int64_t lastX = 0, lastY = 0;
    bool first = true;
    for (const dxf::Vec2& p : pts) {
        int64_t x = (int64_t)std::llround(p.x / db);
        int64_t y = (int64_t)std::llround(p.y / db);
        if (!first && x == lastX && y == lastY) continue;
        xy.push_back(x);
        xy.push_back(y);
        lastX = x;
        lastY = y;
        first = false;
    }
    if (xy.size() < 4) {
        ++res_.stats.skipped;
        return false;
    }
    int64_t widthDb = (int64_t)std::llround(widthUm / db);
    if (widthDb < 1) widthDb = 1;
    res_.stats.paths++;
    res_.stats.points += (long long)xy.size() / 2;
    writer_->path(layer, dt, widthDb, xy);
    return true;
}

void Converter::emitShape(const Shape& s, gds::Writer* w) {
    if (s.text) {
        if (!w) {
            if (countPreview_ && countOnly_) ++res_.stats.texts;
            return;
        }
        if (s.str.empty()) return;
        int dt = 0;
        w->text(s.layer, dt, w->toDb(s.pos.x), w->toDb(s.pos.y), s.str,
                s.heightUm / opt_.dbUnitUm, s.rotDeg);
        ++res_.stats.texts;
        return;
    }
    if (s.pts.size() < 2) return;

    if (!w) {
        const size_t kMaxShapes = 120000;
        if (countOnly_) {
            if (countPreview_) {
                if (s.closed) ++res_.stats.boundaries;
                else ++res_.stats.paths;
            }
            ++previewShapeCount_;
            previewPointCount_ += s.pts.size();
            return;
        }
        if (res_.previewTruncated) return;
        if (res_.preview.size() >= kMaxShapes) {
            res_.previewTruncated = true;
            return;
        }
        std::vector<dxf::Vec2> pts;
        if (previewStride_ > 1 && s.pts.size() > previewStride_ * 4) {
            // Thin the outline for display only; the GDS file keeps full detail.
            pts.reserve(s.pts.size() / previewStride_ + 2);
            for (size_t i = 0; i < s.pts.size(); i += previewStride_) pts.push_back(s.pts[i]);
            if (!s.closed && !s.pts.empty()) pts.push_back(s.pts.back());
        } else {
            pts = s.pts;
        }
        PreviewPath p;
        p.pts = pts;
        res_.previewPoints += p.pts.size();
        p.closed = s.closed;
        p.widthUm = s.widthUm;
        p.layer = s.layer;
        if (s.closed) geom::orientCCW(p.pts);
        res_.preview.push_back(std::move(p));
        return;
    }

    writer_ = w;
    if (s.closed) {
        emitBoundary(s.pts, s.layer, 0);
    } else {
        double width = s.widthUm > 0.0 ? s.widthUm : opt_.pathWidthUm;
        emitPath(s.pts, s.layer, 0, width);
    }
    writer_ = nullptr;
}

void Converter::walk(const std::vector<dxf::Entity>& ents, const Xform& xf, int depth,
                     gds::Writer* w, bool baking) {
    for (const dxf::Entity& e : ents) {
        if (e.type == dxf::EType::Insert) {
            if (e.block.empty()) {
                ++res_.stats.skipped;
                continue;
            }
            handleInsert(e, xf, depth, w, baking);
            continue;
        }
        std::vector<Shape> shapes;
        extract(e, xf, depth, shapes);
        for (const Shape& s : shapes) {
            // Transformed coordinates are already in micrometres.
            Shape fixed = s;
            emitShape(fixed, w);
        }
    }
}

bool Converter::run(const std::string& outPath) {
    std::string note;
    uf_ = unitFactorUm(doc_, opt_, &note);
    if (!(uf_ > 0.0)) {
        res_.error = "cannot determine drawing units";
        return false;
    }
    res_.unitFactorUm = uf_;
    res_.unitText = note;
    log(note);

    buildLayerMap(doc_, res_.layers);
    for (const LayerOverride& ov : opt_.layerOverrides) {
        for (LayerMapping& m : res_.layers) {
            if (m.name == ov.name) {
                m.layer = ov.layer;
                m.datatype = ov.datatype;
                break;
            }
        }
    }
    for (const LayerMapping& m : res_.layers) {
        layerNum_[m.name] = {m.layer, m.datatype};
    }
    log("layers: " + std::to_string(res_.layers.size()) + ", cells: " +
        std::to_string(doc_.blocks.size()));

    buildCells();

    // Library name from the output file name.
    std::string lib = "DXF2GDS";
    {
        size_t slash = outPath.find_last_of("/\\");
        std::string base = slash == std::string::npos ? outPath : outPath.substr(slash + 1);
        size_t dot = base.find_last_of('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        std::string s;
        for (unsigned char c : base) {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                c == '_') {
                s.push_back((char)c);
            }
        }
        if (!s.empty()) lib = s.substr(0, 32);
    }

    if (!opt_.dryRun) {
        gds::Writer w;
        std::string err;
        if (!w.open(outPath, lib, opt_.dbUnitUm, &err)) {
            res_.error = err;
            return false;
        }
        emitAllCells(w);
        w.beginStruct("TOP");
        walk(doc_.ents, Xform(), 0, &w, false);
        w.endStruct();
        if (!w.close()) {
            res_.error = "write failed (disk full?)";
            return false;
        }
        if (w.overflowed()) log("warning: some coordinates exceeded the GDSII int32 range");
    }
    countPreview_ = opt_.dryRun;

    // Preview pass: identical traversal, geometry collected instead of written.
    // A cheap counting walk first tells us how much the drawing can be thinned
    // for display without dropping any figure.
    countOnly_ = true;
    previewShapeCount_ = previewPointCount_ = 0;
    walk(doc_.ents, Xform(), 0, nullptr, true);
    countOnly_ = false;
    const size_t kPreviewBudget = 350000;
    previewStride_ =
        previewPointCount_ > kPreviewBudget ? (previewPointCount_ + kPreviewBudget - 1) / kPreviewBudget : 1;
    walk(doc_.ents, Xform(), 0, nullptr, true);
    res_.hasBBox = !res_.preview.empty();
    if (res_.hasBBox) {
        res_.minX = res_.minY = 1e300;
        res_.maxX = res_.maxY = -1e300;
        for (const PreviewPath& p : res_.preview) {
            for (const dxf::Vec2& v : p.pts) {
                res_.minX = std::min(res_.minX, v.x);
                res_.minY = std::min(res_.minY, v.y);
                res_.maxX = std::max(res_.maxX, v.x);
                res_.maxY = std::max(res_.maxY, v.y);
            }
        }
        if (res_.maxX <= res_.minX || res_.maxY <= res_.minY) res_.hasBBox = false;
    }
    for (auto& kv : skippedByType_) {
        log("unsupported " + kv.first + " x" + std::to_string(kv.second));
    }
    if (asciiDropped_) log("note: text was reduced to ASCII for GDSII");
    res_.ok = true;
    return true;
}

bool convert(const dxf::Doc& doc, const Options& o, const std::string& outPath, Result& res) {
    res = Result();
    Converter c(doc, o, res);
    return c.run(outPath);
}

}  // namespace conv
