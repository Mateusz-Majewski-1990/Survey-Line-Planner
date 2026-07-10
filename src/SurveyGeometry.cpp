#include "SurveyGeometry.h"

#include <algorithm>
#include <cmath>

namespace {
struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

Vec2 operator+(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
Vec2 operator-(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
Vec2 operator*(const Vec2& a, double s) { return {a.x * s, a.y * s}; }

double length(const Vec2& v) { return std::hypot(v.x, v.y); }
Vec2 normalize(const Vec2& v) {
    const double len = length(v);
    if (len < 1e-9) {
        return {0.0, 0.0};
    }
    return {v.x / len, v.y / len};
}
Vec2 perpendicular(const Vec2& v) { return {-v.y, v.x}; }

Vec2 toVec(const UtmPoint& p) { return {p.easting, p.northing}; }
UtmPoint toPoint(const Vec2& v) { return {v.x, v.y}; }

Vec2 intersectOffsetLines(const Vec2& p1, const Vec2& d1, const Vec2& p2, const Vec2& d2) {
    const double cross = d1.x * d2.y - d1.y * d2.x;
    if (std::abs(cross) < 1e-12) {
        return {(p1.x + p2.x) * 0.5, (p1.y + p2.y) * 0.5};
    }
    const Vec2 diff = p2 - p1;
    const double t = (diff.x * d2.y - diff.y * d2.x) / cross;
    return p1 + d1 * t;
}
}

double SurveyGeometry::segmentLength(const UtmPoint& a, const UtmPoint& b) {
    return std::hypot(b.easting - a.easting, b.northing - a.northing);
}

double SurveyGeometry::polylineLength(const std::vector<UtmPoint>& points) {
    if (points.size() < 2) {
        return 0.0;
    }
    double total = 0.0;
    for (size_t i = 1; i < points.size(); ++i) {
        total += segmentLength(points[i - 1], points[i]);
    }
    return total;
}

UtmPoint SurveyGeometry::polylineLabelPoint(const std::vector<UtmPoint>& points) {
    if (points.empty()) {
        return {};
    }
    if (points.size() == 1) {
        return points.front();
    }

    const double half = polylineLength(points) * 0.5;
    double walked = 0.0;
    for (size_t i = 1; i < points.size(); ++i) {
        const double segLen = segmentLength(points[i - 1], points[i]);
        if (walked + segLen >= half) {
            const double t = (half - walked) / segLen;
            return {
                points[i - 1].easting + t * (points[i].easting - points[i].easting),
                points[i - 1].northing + t * (points[i].northing - points[i].northing)
            };
        }
        walked += segLen;
    }
    return points.back();
}

std::vector<UtmPoint> SurveyGeometry::offsetPolyline(const std::vector<UtmPoint>& points, double offsetMeters) {
    if (points.size() < 2) {
        return points;
    }

    const size_t n = points.size();
    std::vector<UtmPoint> result(n);

    for (size_t i = 0; i < n; ++i) {
        if (i == 0) {
            const Vec2 dir = normalize(toVec(points[1]) - toVec(points[0]));
            const Vec2 nrm = perpendicular(dir);
            result[0] = toPoint(toVec(points[0]) + nrm * offsetMeters);
        } else if (i + 1 == n) {
            const Vec2 dir = normalize(toVec(points[i]) - toVec(points[i - 1]));
            const Vec2 nrm = perpendicular(dir);
            result[i] = toPoint(toVec(points[i]) + nrm * offsetMeters);
        } else {
            const Vec2 dirA = normalize(toVec(points[i]) - toVec(points[i - 1]));
            const Vec2 dirB = normalize(toVec(points[i + 1]) - toVec(points[i]));
            const Vec2 nrmA = perpendicular(dirA);
            const Vec2 nrmB = perpendicular(dirB);
            const Vec2 offA = toVec(points[i - 1]) + nrmA * offsetMeters;
            const Vec2 offB = toVec(points[i]) + nrmB * offsetMeters;
            result[i] = toPoint(intersectOffsetLines(offA, dirA, offB, dirB));
        }
    }
    return result;
}

UtmPoint SurveyGeometry::perpendicularSnapPoint(const UtmPoint& prevPrev, const UtmPoint& prev, const UtmPoint& click) {
    const Vec2 segDir = normalize(toVec(prev) - toVec(prevPrev));
    if (length(segDir) < 1e-9) {
        return click;
    }
    const Vec2 perpDir = normalize(perpendicular(segDir));
    const Vec2 fromPrev = toVec(click) - toVec(prev);
    const double t = fromPrev.x * perpDir.x + fromPrev.y * perpDir.y;
    return toPoint(toVec(prev) + perpDir * t);
}

double SurveyGeometry::distancePointToSegment(const UtmPoint& point, const UtmPoint& a, const UtmPoint& b) {
    const Vec2 ap = toVec(point) - toVec(a);
    const Vec2 ab = toVec(b) - toVec(a);
    const double abLenSq = ab.x * ab.x + ab.y * ab.y;
    if (abLenSq < 1e-12) {
        return length(ap);
    }
    double t = (ap.x * ab.x + ap.y * ab.y) / abLenSq;
    t = std::clamp(t, 0.0, 1.0);
    const Vec2 closest = toVec(a) + ab * t;
    return length(toVec(point) - closest);
}

double SurveyGeometry::distancePointToPolyline(const UtmPoint& point, const std::vector<UtmPoint>& points) {
    if (points.size() < 2) {
        return 1e12;
    }
    double minDist = 1e12;
    for (size_t i = 1; i < points.size(); ++i) {
        minDist = std::min(minDist, distancePointToSegment(point, points[i - 1], points[i]));
    }
    return minDist;
}
