#include "Coordinates.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;
constexpr double kWgs84A = 6378137.0;
constexpr double kWgs84F = 1.0 / 298.257223563;
constexpr double kWgs84E2 = kWgs84F * (2.0 - kWgs84F);
constexpr double kK0 = 0.9996;
constexpr double kMercatorOriginShift = kPi * kWgs84A;
}

void CoordinateSystem::setZone(int zone, bool northernHemisphere) {
    zone_ = zone;
    northern_ = northernHemisphere;
}

int CoordinateSystem::epsgCode() const {
    return northern_ ? (25800 + zone_) : (25800 + zone_); // ETRS89 UTM for Europe
}

UtmPoint CoordinateSystem::wgs84ToUtm(const Wgs84Point& wgs) const {
    const double latRad = wgs.lat * kDegToRad;
    const double lonRad = wgs.lon * kDegToRad;
    const double lonOrigin = ((zone_ - 1) * 6 - 180 + 3) * kDegToRad;

    const double sinLat = std::sin(latRad);
    const double cosLat = std::cos(latRad);
    const double tanLat = std::tan(latRad);

    const double ePrime2 = kWgs84E2 / (1.0 - kWgs84E2);
    const double n = kWgs84A / std::sqrt(1.0 - kWgs84E2 * sinLat * sinLat);
    const double t = tanLat * tanLat;
    const double c = ePrime2 * cosLat * cosLat;
    const double a = cosLat * (lonRad - lonOrigin);

    const double e4 = kWgs84E2 * kWgs84E2;
    const double e6 = e4 * kWgs84E2;
    const double m = kWgs84A * ((1.0 - kWgs84E2 / 4.0 - 3.0 * e4 / 64.0 - 5.0 * e6 / 256.0) * latRad
        - (3.0 * kWgs84E2 / 8.0 + 3.0 * e4 / 32.0 + 45.0 * e6 / 1024.0) * std::sin(2.0 * latRad)
        + (15.0 * e4 / 256.0 + 45.0 * e6 / 1024.0) * std::sin(4.0 * latRad)
        - (35.0 * e6 / 3072.0) * std::sin(6.0 * latRad));

    const double a2 = a * a;
    const double a3 = a2 * a;
    const double a4 = a3 * a;
    const double a5 = a4 * a;
    const double a6 = a5 * a;

    UtmPoint utm;
    utm.easting = kK0 * n * (a + (1.0 - t + c) * a3 / 6.0
        + (5.0 - 18.0 * t + t * t + 72.0 * c - 58.0 * ePrime2) * a5 / 120.0)
        + 500000.0;
    utm.northing = kK0 * (m + n * tanLat * (a2 / 2.0
        + (5.0 - t + 9.0 * c + 4.0 * c * c) * a4 / 24.0
        + (61.0 - 58.0 * t + t * t + 600.0 * c - 330.0 * ePrime2) * a6 / 720.0));

    if (!northern_) {
        utm.northing += 10000000.0;
    }
    return utm;
}

Wgs84Point CoordinateSystem::utmToWgs84(const UtmPoint& utm) const {
    double x = utm.easting - 500000.0;
    double y = utm.northing;
    if (!northern_) {
        y -= 10000000.0;
    }
    y /= kK0;
    x /= kK0;

    const double ePrime2 = kWgs84E2 / (1.0 - kWgs84E2);
    const double e4 = kWgs84E2 * kWgs84E2;
    const double e6 = e4 * kWgs84E2;
    const double m = y;
    const double mu = m / (kWgs84A * (1.0 - kWgs84E2 / 4.0 - 3.0 * e4 / 64.0 - 5.0 * e6 / 256.0));

    const double e1 = (1.0 - std::sqrt(1.0 - kWgs84E2)) / (1.0 + std::sqrt(1.0 - kWgs84E2));
    const double e12 = e1 * e1;
    const double e13 = e12 * e1;
    const double e14 = e13 * e1;

    const double phi1 = mu
        + (3.0 * e1 / 2.0 - 27.0 * e13 / 32.0) * std::sin(2.0 * mu)
        + (21.0 * e12 / 16.0 - 55.0 * e14 / 32.0) * std::sin(4.0 * mu)
        + (151.0 * e13 / 96.0) * std::sin(6.0 * mu)
        + (1097.0 * e14 / 512.0) * std::sin(8.0 * mu);

    const double sinPhi1 = std::sin(phi1);
    const double cosPhi1 = std::cos(phi1);
    const double tanPhi1 = std::tan(phi1);

    const double n1 = kWgs84A / std::sqrt(1.0 - kWgs84E2 * sinPhi1 * sinPhi1);
    const double t1 = tanPhi1 * tanPhi1;
    const double c1 = ePrime2 * cosPhi1 * cosPhi1;
    const double r1 = kWgs84A * (1.0 - kWgs84E2) / std::pow(1.0 - kWgs84E2 * sinPhi1 * sinPhi1, 1.5);
    const double d = x / n1;

    const double d2 = d * d;
    const double d3 = d2 * d;
    const double d4 = d3 * d;
    const double d5 = d4 * d;
    const double d6 = d5 * d;

    Wgs84Point wgs;
    wgs.lat = phi1 - (n1 * tanPhi1 / r1) * (d2 / 2.0
        - (5.0 + 3.0 * t1 + 10.0 * c1 - 4.0 * c1 * c1 - 9.0 * ePrime2) * d4 / 24.0
        + (61.0 + 90.0 * t1 + 298.0 * c1 + 45.0 * t1 * t1 - 252.0 * ePrime2 - 3.0 * c1 * c1) * d6 / 720.0);
    wgs.lat *= kRadToDeg;

    const double lonOrigin = (zone_ - 1) * 6 - 180 + 3;
    wgs.lon = lonOrigin + (d - (1.0 + 2.0 * t1 + c1) * d3 / 6.0
        + (5.0 - 2.0 * c1 + 28.0 * t1 - 3.0 * c1 * c1 + 8.0 * ePrime2 + 24.0 * t1 * t1) * d5 / 120.0)
        / cosPhi1 * kRadToDeg;

    return wgs;
}

WebMercatorPoint CoordinateSystem::wgs84ToWebMercator(const Wgs84Point& wgs) {
    WebMercatorPoint p;
    p.x = wgs.lon * kMercatorOriginShift / 180.0;
    const double latRad = std::clamp(wgs.lat, -85.05112878, 85.05112878) * kDegToRad;
    p.y = std::log(std::tan(kPi / 4.0 + latRad / 2.0)) * kWgs84A;
    return p;
}

Wgs84Point CoordinateSystem::webMercatorToWgs84(const WebMercatorPoint& merc) {
    Wgs84Point wgs;
    wgs.lon = merc.x / kMercatorOriginShift * 180.0;
    const double latRad = 2.0 * std::atan(std::exp(merc.y / kWgs84A)) - kPi / 2.0;
    wgs.lat = latRad * kRadToDeg;
    return wgs;
}

int CoordinateSystem::guessUtmZone(double lon) {
    return static_cast<int>(std::floor((lon + 180.0) / 6.0)) + 1;
}

std::string CoordinateSystem::formatUtm(const UtmPoint& utm, int zone, bool northern) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(3)
        << utm.easting << ", " << utm.northing
        << " (" << zone << (northern ? "N" : "S") << ")";
    return oss.str();
}
