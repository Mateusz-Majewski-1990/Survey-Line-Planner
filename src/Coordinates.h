#pragma once

#include <string>

struct Wgs84Point {
    double lat = 0.0;
    double lon = 0.0;
};

struct UtmPoint {
    double easting = 0.0;
    double northing = 0.0;
};

struct WebMercatorPoint {
    double x = 0.0;
    double y = 0.0;
};

class CoordinateSystem {
public:
    void setZone(int zone, bool northernHemisphere);
    int zone() const { return zone_; }
    bool northernHemisphere() const { return northern_; }
    int epsgCode() const;

    UtmPoint wgs84ToUtm(const Wgs84Point& wgs) const;
    Wgs84Point utmToWgs84(const UtmPoint& utm) const;

    static WebMercatorPoint wgs84ToWebMercator(const Wgs84Point& wgs);
    static Wgs84Point webMercatorToWgs84(const WebMercatorPoint& merc);
    static int guessUtmZone(double lon);

    static std::string formatUtm(const UtmPoint& utm, int zone, bool northern);

private:
    int zone_ = 34;
    bool northern_ = true;
};
