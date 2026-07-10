#pragma once

#include "Coordinates.h"

#include <vector>

struct SurveyLine {
    int id = 1;
    std::string name = "Line 1";
    std::vector<UtmPoint> points;
};

class SurveyGeometry {
public:
    static double segmentLength(const UtmPoint& a, const UtmPoint& b);
    static double polylineLength(const std::vector<UtmPoint>& points);
    static UtmPoint polylineLabelPoint(const std::vector<UtmPoint>& points);
    static std::vector<UtmPoint> offsetPolyline(const std::vector<UtmPoint>& points, double offsetMeters);
    static UtmPoint perpendicularSnapPoint(const UtmPoint& prevPrev, const UtmPoint& prev, const UtmPoint& click);
    static double distancePointToSegment(const UtmPoint& point, const UtmPoint& a, const UtmPoint& b);
    static double distancePointToPolyline(const UtmPoint& point, const std::vector<UtmPoint>& points);
};
