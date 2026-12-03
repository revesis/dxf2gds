// geom.cpp - geometry helpers.
#include "geom.h"

#include <algorithm>
#include <cmath>

namespace geom {
namespace {
constexpr int kMaxArcSegments = 4096;

double alphaFor(int j, int k, int p, int r, const std::vector<double>& U, double u) {
    double i0 = U[j + k - p];
    double i1 = U[j + 1 + k - r];
    if (i1 - i0 <= 0.0) return 0.0;
    return (u - i0) / (i1 - i0);
}
}  // namespace

double length(Vec2 a) { return std::sqrt(a.x * a.x + a.y * a.y); }

double polygonArea(const std::vector<Vec2>& pts) {
    if (pts.size() < 3) return 0.0;
    double s = 0.0;
    for (size_t i = 0, n = pts.size(); i < n; ++i) {
        const Vec2& a = pts[i];
        const Vec2& b = pts[(i + 1) % n];
        s += a.x * b.y - b.x * a.y;
    }
    return 0.5 * s;
}

void orientCCW(std::vector<Vec2>& pts) {
    if (polygonArea(pts) < 0.0) std::reverse(pts.begin(), pts.end());
}

void simplifyRing(std::vector<Vec2>& pts, double eps) {
    if (pts.size() < 2) return;
    std::vector<Vec2> out;
    out.reserve(pts.size());
    for (const Vec2& p : pts) {
        if (!out.empty()) {
            double dx = p.x - out.back().x, dy = p.y - out.back().y;
            if (dx * dx + dy * dy <= eps * eps) continue;
        }
        out.push_back(p);
    }
    pts.swap(out);
}

int arcSegments(double r, double sweep, double tol) {
    if (sweep <= 0.0) return 1;
    if (r <= 1e-12) return 1;
    if (tol <= 0.0 || tol >= r) return std::max(4, (int)std::ceil(sweep / (kPi / 2.0)));
    double dtheta = 2.0 * std::acos(1.0 - tol / r);
    if (dtheta <= 0.0) dtheta = 1e-3;
    int n = (int)std::ceil(sweep / dtheta);
    return std::min(std::max(n, 3), kMaxArcSegments);
}

void appendArc(std::vector<Vec2>& out, Vec2 center, double r, double a0, double sweep, double tol) {
    if (std::fabs(sweep) < 1e-9) {
        out.push_back(Vec2{center.x + r * std::cos(a0), center.y + r * std::sin(a0)});
        return;
    }
    int n = arcSegments(r, std::fabs(sweep), tol);
    for (int i = 1; i <= n; ++i) {
        double a = a0 + sweep * (double)i / (double)n;
        out.push_back(Vec2{center.x + r * std::cos(a), center.y + r * std::sin(a)});
    }
}

void appendBulge(std::vector<Vec2>& out, Vec2 p0, Vec2 p1, double bulge, double tol) {
    if (std::fabs(bulge) < 1e-12) return;
    Vec2 d{p1.x - p0.x, p1.y - p0.y};
    double chord = length(d);
    if (chord < 1e-12) return;
    double theta = 4.0 * std::atan(bulge);  // signed sweep, CCW when > 0
    double half = std::fabs(theta) * 0.5;
    double s = std::sin(half);
    if (s < 1e-9) return;
    double r = chord / (2.0 * s);
    Vec2 nrm{-d.y / chord, d.x / chord};
    double off = (chord * 0.5) / std::tan(theta * 0.5);
    Vec2 c{(p0.x + p1.x) * 0.5 + nrm.x * off, (p0.y + p1.y) * 0.5 + nrm.y * off};
    double a0 = std::atan2(p0.y - c.y, p0.x - c.x);
    // Interior points only: the final point is already the next vertex.
    int n = arcSegments(r, half * 2.0, tol);
    for (int i = 1; i < n; ++i) {
        double a = a0 + theta * (double)i / (double)n;
        out.push_back(Vec2{c.x + r * std::cos(a), c.y + r * std::sin(a)});
    }
}

void flattenPolyline(const std::vector<Vec2>& pts, const std::vector<double>& bulges, bool closed,
                     double tol, std::vector<Vec2>& out) {
    out.clear();
    size_t n = pts.size();
    if (n == 0) return;
    if (n == 1) {
        out.push_back(pts[0]);
        return;
    }
    size_t segs = closed ? n : n - 1;
    out.reserve(segs * 4 + 8);
    for (size_t i = 0; i < segs; ++i) {
        Vec2 a = pts[i];
        Vec2 b = pts[(i + 1) % n];
        out.push_back(a);
        double bg = (i < bulges.size()) ? bulges[i] : 0.0;
        appendBulge(out, a, b, bg, tol);
    }
    if (closed) {
        out.push_back(out.front());
    } else {
        out.push_back(pts[n - 1]);
    }
}

void flattenEllipse(Vec2 center, Vec2 majorAxis, double ratio, double p0, double p1, double tol,
                    std::vector<Vec2>& out) {
    out.clear();
    double a = length(majorAxis);
    if (a < 1e-12) return;
    double b = a * ratio;
    double rmax = std::max(a, std::fabs(b));
    int n = arcSegments(rmax, std::fabs(p1 - p0), tol);
    Vec2 minor{-majorAxis.y * ratio, majorAxis.x * ratio};
    for (int i = 0; i <= n; ++i) {
        double t = p0 + (p1 - p0) * (double)i / (double)n;
        double ct = std::cos(t), st = std::sin(t);
        out.push_back(Vec2{center.x + majorAxis.x * ct + minor.x * st,
                           center.y + majorAxis.y * ct + minor.y * st});
    }
}

void flattenSpline(const std::vector<Vec2>& ctrl, const std::vector<double>& knotsIn,
                   const std::vector<double>& weightsIn, int degree, bool closed, double tol,
                   std::vector<Vec2>& out) {
    out.clear();
    int n = (int)ctrl.size() - 1;  // last control point index
    int p = std::max(1, std::min(degree, n));
    if (n < p) {
        out = ctrl;
        return;
    }
    std::vector<double> U;
    if ((int)knotsIn.size() == n + p + 2) {
        U = knotsIn;
    } else {
        U.resize(n + p + 2, 0.0);
        for (int i = 0; i <= n + p + 1; ++i) {
            if (i <= p) U[i] = 0.0;
            else if (i >= n + 1) U[i] = (double)(n - p + 1);
            else U[i] = (double)(i - p);
        }
    }
    std::vector<double> W = weightsIn;
    if (W.size() != ctrl.size()) W.assign(ctrl.size(), 1.0);

    double u0 = U[p];
    double u1 = U[n + 1];
    if (u1 - u0 <= 1e-12) {
        out = ctrl;
        return;
    }
    int spanSeg = std::max(8, (n - p + 1) * 12);
    int nSeg = spanSeg;
    // Keep the sample count in a sane range for large control nets, but never
    // below what the chord tolerance needs.
    if (nSeg > 4096) nSeg = 4096;

    double scale = 0.0;
    for (const Vec2& pv : ctrl) {
        scale = std::max(scale, std::fabs(pv.x));
        scale = std::max(scale, std::fabs(pv.y));
    }
    if (tol > 0.0 && scale > 0.0) {
        int needed = (int)std::ceil(std::sqrt(scale / std::max(tol, 1e-9)) * 8.0);
        nSeg = std::min(4096, std::max(nSeg, needed));
    }

    out.reserve((size_t)nSeg + 2);
    std::vector<double> dx(p + 1), dy(p + 1), dw(p + 1);
    for (int i = 0; i <= nSeg; ++i) {
        double u = u0 + (u1 - u0) * (double)i / (double)nSeg;
        if (i == nSeg) u = u1;
        int k = p;
        for (int j = p; j <= n; ++j) {
            if (u >= U[j] && u < U[j + 1]) {
                k = j;
                break;
            }
            k = n;
        }
        for (int j = 0; j <= p; ++j) {
            int idx = k - p + j;
            if (idx < 0) idx = 0;
            if (idx > n) idx = n;
            double w = W[idx];
            dx[j] = ctrl[idx].x * w;
            dy[j] = ctrl[idx].y * w;
            dw[j] = w;
        }
        for (int r = 1; r <= p; ++r) {
            for (int j = p; j >= r; --j) {
                double a = alphaFor(j, k, p, r, U, u);
                dx[j] = dx[j - 1] * (1.0 - a) + dx[j] * a;
                dy[j] = dy[j - 1] * (1.0 - a) + dy[j] * a;
                dw[j] = dw[j - 1] * (1.0 - a) + dw[j] * a;
            }
        }
        double w = std::fabs(dw[p]) < 1e-12 ? 1.0 : dw[p];
        out.push_back(Vec2{dx[p] / w, dy[p] / w});
    }
    if (closed && !out.empty()) out.push_back(out.front());
}

}  // namespace geom
