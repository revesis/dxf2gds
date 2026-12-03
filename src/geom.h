// geom.h - 2D geometry helpers shared by the converter and the preview.
#pragma once

#include <vector>

#include "dxf.h"

namespace geom {

using Vec2 = dxf::Vec2;

constexpr double kPi = 3.14159265358979323846;

double length(Vec2 a);
double polygonArea(const std::vector<Vec2>& pts);
void orientCCW(std::vector<Vec2>& pts);
// Removes repeated and almost-coincident consecutive points. If `closed`, the
// duplicate closing point is kept.
void simplifyRing(std::vector<Vec2>& pts, double eps);

// Number of straight segments needed to approximate a circular arc of radius r
// and sweep (radians) within chord tolerance `tol`.
int arcSegments(double r, double sweep, double tol);

// Appends the arc from angle a0 (radians) sweeping `sweep` radians. The start
// point is not appended, the end point is.
void appendArc(std::vector<Vec2>& out, Vec2 center, double r, double a0, double sweep, double tol);

// Appends the intermediate points of a polyline bulge segment (p0 -> p1).
void appendBulge(std::vector<Vec2>& out, Vec2 p0, Vec2 p1, double bulge, double tol);

// Flattens a (lw)polyline, honouring bulges. Result includes the first point
// and, when closed, repeats it at the end.
void flattenPolyline(const std::vector<Vec2>& pts, const std::vector<double>& bulges, bool closed,
                     double tol, std::vector<Vec2>& out);

void flattenEllipse(Vec2 center, Vec2 majorAxis, double ratio, double p0, double p1, double tol,
                    std::vector<Vec2>& out);

// Rational de Boor evaluation of a spline; builds a clamped knot vector when the
// entity does not carry one.
void flattenSpline(const std::vector<Vec2>& ctrl, const std::vector<double>& knots,
                   const std::vector<double>& weights, int degree, bool closed, double tol,
                   std::vector<Vec2>& out);

}  // namespace geom
