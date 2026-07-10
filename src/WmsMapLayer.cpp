#include "WmsMapLayer.h"

#include "Coordinates.h"
#include "HttpClient.h"
#include "TileMapLayer.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <thread>

namespace {
std::wstring toWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring wide(size - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), size);
    return wide;
}

std::string urlEncode(const std::string& value) {
    std::ostringstream encoded;
    encoded.fill('0');
    encoded << std::hex;
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded << c;
        } else {
            encoded << '%' << std::uppercase << static_cast<int>(c) << std::nouppercase;
        }
    }
    return encoded.str();
}

std::string formatFixed(double value) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::fixed << std::setprecision(8) << value;
    return stream.str();
}
}

void WmsMapLayer::requestMap(MapSource source, const MapViewState& view, int pixelWidth, int pixelHeight,
    ReadyCallback onReady) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (loading_) {
            return;
        }
        loading_ = true;
        lastError_.clear();
    }

    const int maxDim = 1024;
    const int reqW = std::max(64, std::min(pixelWidth, maxDim));
    const int reqH = std::max(64, std::min(pixelHeight, maxDim));
    const std::wstring url = buildUrl(source, view, reqW, reqH);
    std::thread(&WmsMapLayer::worker, this, url, std::move(onReady)).detach();
}

bool WmsMapLayer::isLoading() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return loading_;
}

std::string WmsMapLayer::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

std::wstring WmsMapLayer::buildUrl(MapSource source, const MapViewState& view, int width, int height) {
    const Wgs84Point center{view.centerLat, view.centerLon};
    const WebMercatorPoint centerMerc = CoordinateSystem::wgs84ToWebMercator(center);

    const double metersPerPixel = TileMapLayer::metersPerPixel(view.tileZoom, view.centerLat);
    const double halfWidth = (width * metersPerPixel) / 2.0;
    const double halfHeight = (height * metersPerPixel) / 2.0;

    const double minX = centerMerc.x - halfWidth;
    const double maxX = centerMerc.x + halfWidth;
    const double minY = centerMerc.y - halfHeight;
    const double maxY = centerMerc.y + halfHeight;

    std::ostringstream bbox;
    bbox.imbue(std::locale::classic());
    bbox << formatFixed(minX) << ',' << formatFixed(minY) << ','
         << formatFixed(maxX) << ',' << formatFixed(maxY);

    std::ostringstream url;
    url.imbue(std::locale::classic());
    if (source == MapSource::EmodnetBathymetry) {
        url << "https://ows.emodnet-bathymetry.eu/wms?"
            << "SERVICE=WMS&VERSION=1.3.0&REQUEST=GetMap"
            << "&LAYERS=" << urlEncode("emodnet:mean")
            << "&STYLES=multicolour"
            << "&CRS=EPSG:3857"
            << "&BBOX=" << bbox.str()
            << "&WIDTH=" << width
            << "&HEIGHT=" << height
            << "&FORMAT=image/png"
            << "&TRANSPARENT=FALSE";
    } else {
        url << "https://gis.charttools.noaa.gov/arcgis/rest/services/MCS/NOAAChartDisplay/MapServer/exts/MaritimeChartService/WMSServer?"
            << "SERVICE=WMS&VERSION=1.3.0&REQUEST=GetMap"
            << "&LAYERS=0"
            << "&STYLES=default"
            << "&CRS=EPSG:3857"
            << "&BBOX=" << bbox.str()
            << "&WIDTH=" << width
            << "&HEIGHT=" << height
            << "&FORMAT=image/png"
            << "&TRANSPARENT=FALSE";
    }

    return toWide(url.str());
}

void WmsMapLayer::worker(std::wstring url, ReadyCallback onReady) {
    std::vector<unsigned char> body;
    std::string error;
    const bool ok = HttpClient::get(url, body, error);

    if (!ok) {
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = error;
        loading_ = false;
        if (onReady) {
            onReady({}, 0, 0);
        }
        return;
    }

    if (onReady) {
        onReady(body, 0, 0);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    loading_ = false;
}
