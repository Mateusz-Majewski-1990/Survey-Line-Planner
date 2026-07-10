#include "TileMapLayer.h"

#include "HttpClient.h"
#include "MapTypes.h"
#include "stb_image.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <thread>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTileSize = 256.0;
constexpr double kEarthRadius = 6378137.0;
constexpr double kOriginShift = kPi * kEarthRadius;

std::wstring toWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring wide(size - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), size);
    return wide;
}

SDL_Texture* textureFromPng(SDL_Renderer* renderer, const std::vector<unsigned char>& png) {
    int w = 0;
    int h = 0;
    int comp = 0;
    unsigned char* pixels = stbi_load_from_memory(png.data(), static_cast<int>(png.size()), &w, &h, &comp, 4);
    if (!pixels) {
        return nullptr;
    }
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (texture) {
        SDL_UpdateTexture(texture, nullptr, pixels, w * 4);
    }
    stbi_image_free(pixels);
    return texture;
}

struct TileViewLayout {
    int fetchZoom = 0;
    double pixelScale = 1.0;
    double topLeftDisplayPx = 0.0;
    double topLeftDisplayPy = 0.0;
    double topLeftFetchPx = 0.0;
    double topLeftFetchPy = 0.0;
    int minTileX = 0;
    int minTileY = 0;
    int maxTileX = 0;
    int maxTileY = 0;
    int maxIndex = 0;
};

TileViewLayout buildTileViewLayout(MapSource source, const MapViewState& view, int mapW, int mapH,
    int panOffsetX, int panOffsetY) {
    TileViewLayout layout{};
    const int nativeMax = mapSourceMaxNativeZoom(source);
    layout.fetchZoom = std::min(view.tileZoom, nativeMax);
    const int overzoomLevels = view.tileZoom - layout.fetchZoom;
    layout.pixelScale = std::ldexp(1.0, overzoomLevels);

    double centerPx = 0.0;
    double centerPy = 0.0;
    TileMapLayer::latLonToWorldPx(view.centerLat, view.centerLon, view.tileZoom, centerPx, centerPy);
    layout.topLeftDisplayPx = centerPx - mapW / 2.0 - panOffsetX;
    layout.topLeftDisplayPy = centerPy - mapH / 2.0 - panOffsetY;
    layout.topLeftFetchPx = layout.topLeftDisplayPx / layout.pixelScale;
    layout.topLeftFetchPy = layout.topLeftDisplayPy / layout.pixelScale;

    layout.minTileX = static_cast<int>(std::floor(layout.topLeftFetchPx / kTileSize));
    layout.minTileY = static_cast<int>(std::floor(layout.topLeftFetchPy / kTileSize));
    layout.maxTileX = static_cast<int>(std::floor((layout.topLeftFetchPx + mapW / layout.pixelScale) / kTileSize));
    layout.maxTileY = static_cast<int>(std::floor((layout.topLeftFetchPy + mapH / layout.pixelScale) / kTileSize));
    layout.maxIndex = static_cast<int>(std::pow(2, layout.fetchZoom));
    return layout;
}
}

bool TileMapLayer::TileKey::operator<(const TileKey& other) const {
    if (source != other.source) {
        return source < other.source;
    }
    if (z != other.z) {
        return z < other.z;
    }
    if (x != other.x) {
        return x < other.x;
    }
    return y < other.y;
}

TileMapLayer::~TileMapLayer() {
    cache_.clear();
}

void TileMapLayer::clear(SDL_Renderer* renderer) {
    (void)renderer;
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& entry : cache_) {
        if (entry.second.texture) {
            SDL_DestroyTexture(entry.second.texture);
            entry.second.texture = nullptr;
        }
    }
    cache_.clear();
    completed_.clear();
}

void TileMapLayer::purgeExcept(MapSource source, int zoom, SDL_Renderer* renderer) {
    (void)renderer;
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (it->first.source == source && it->first.z == zoom) {
            ++it;
            continue;
        }
        if (it->second.texture) {
            SDL_DestroyTexture(it->second.texture);
        }
        it = cache_.erase(it);
    }
}

double TileMapLayer::metersPerPixel(int tileZoom, double latitude) {
    return std::cos(latitude * kPi / 180.0) * 2.0 * kPi * kEarthRadius / (kTileSize * std::pow(2.0, tileZoom));
}

void TileMapLayer::latLonToWorldPx(double lat, double lon, int zoom, double& px, double& py) {
    const double scale = kTileSize * std::pow(2.0, zoom);
    px = (lon + 180.0) / 360.0 * scale;
    const double latRad = std::clamp(lat, -85.05112878, 85.05112878) * kPi / 180.0;
    py = (1.0 - std::log(std::tan(latRad) + 1.0 / std::cos(latRad)) / kPi) / 2.0 * scale;
}

void TileMapLayer::worldPxToLatLon(double px, double py, int zoom, double& lat, double& lon) {
    const double scale = kTileSize * std::pow(2.0, zoom);
    lon = px / scale * 360.0 - 180.0;
    const double n = kPi - 2.0 * kPi * py / scale;
    lat = 180.0 / kPi * std::atan(0.5 * (std::exp(n) - std::exp(-n)));
}

std::string TileMapLayer::buildTileUrl(MapSource source, int z, int x, int y) {
    std::ostringstream url;
    url.imbue(std::locale::classic());
    switch (source) {
    case MapSource::SatelliteEox:
        url << "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2021_3857/default/GoogleMapsCompatible/"
            << z << "/" << y << "/" << x << ".jpg";
        break;
    case MapSource::SatelliteEsri:
        url << "https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/"
            << z << "/" << y << "/" << x;
        break;
    case MapSource::OsmStandard:
        url << "https://tile.openstreetmap.org/" << z << "/" << x << "/" << y << ".png";
        break;
    default:
        break;
    }
    return url.str();
}

void TileMapLayer::fetchTile(TileKey key) {
    const std::string url = buildTileUrl(key.source, key.z, key.x, key.y);
    std::thread([this, key, url]() {
        std::vector<unsigned char> body;
        std::string error;
        const bool ok = HttpClient::get(toWide(url), body, error);
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = cache_.find(key);
        if (it != cache_.end()) {
            it->second.loading = false;
        }
        if (!ok) {
            lastError_ = error;
            cache_.erase(key);
            return;
        }
        completed_.push_back({key, std::move(body)});
    }).detach();
}

void TileMapLayer::requestTiles(MapSource source, const MapViewState& view, int mapX, int mapY, int mapW, int mapH,
    int panOffsetX, int panOffsetY) {
    (void)mapX;
    (void)mapY;
    if (!mapSourceUsesTiles(source)) {
        return;
    }

    const TileViewLayout layout = buildTileViewLayout(source, view, mapW, mapH, panOffsetX, panOffsetY);

    std::lock_guard<std::mutex> lock(mutex_);
    lastError_.clear();

    int activeLoads = 0;
    for (const auto& entry : cache_) {
        if (entry.second.loading) {
            ++activeLoads;
        }
    }

    for (int ty = layout.minTileY; ty <= layout.maxTileY; ++ty) {
        if (ty < 0 || ty >= layout.maxIndex) {
            continue;
        }
        for (int tx = layout.minTileX; tx <= layout.maxTileX; ++tx) {
            int wrappedX = tx;
            while (wrappedX < 0) {
                wrappedX += layout.maxIndex;
            }
            while (wrappedX >= layout.maxIndex) {
                wrappedX -= layout.maxIndex;
            }

            const TileKey key{source, layout.fetchZoom, wrappedX, ty};
            auto it = cache_.find(key);
            if (it != cache_.end()) {
                if (it->second.texture || it->second.loading) {
                    continue;
                }
            }
            if (activeLoads >= kMaxConcurrentLoads) {
                continue;
            }
            cache_[key].loading = true;
            ++activeLoads;
            fetchTile(key);
        }
    }

    if (static_cast<int>(cache_.size()) > kMaxCacheTiles) {
        for (auto it = cache_.begin(); it != cache_.end() && static_cast<int>(cache_.size()) > kMaxCacheTiles;) {
            if (!it->second.loading) {
                if (it->second.texture) {
                    SDL_DestroyTexture(it->second.texture);
                }
                it = cache_.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void TileMapLayer::processCompletedTiles(SDL_Renderer* renderer) {
    std::vector<std::pair<TileKey, std::vector<unsigned char>>> completed;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        completed.swap(completed_);
    }

    for (auto& item : completed) {
        SDL_Texture* texture = textureFromPng(renderer, item.second);
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = cache_.find(item.first);
        if (it == cache_.end()) {
            if (texture) {
                SDL_DestroyTexture(texture);
            }
            continue;
        }
        it->second.loading = false;
        if (texture) {
            if (it->second.texture) {
                SDL_DestroyTexture(it->second.texture);
            }
            it->second.texture = texture;
        } else {
            lastError_ = "Failed to decode tile image";
        }
    }
}

void TileMapLayer::render(SDL_Renderer* renderer, MapSource source, int mapX, int mapY, int mapW, int mapH,
    const MapViewState& view, int panOffsetX, int panOffsetY) {
    const TileViewLayout layout = buildTileViewLayout(source, view, mapW, mapH, panOffsetX, panOffsetY);
    const int tilePixelSize = static_cast<int>(kTileSize * layout.pixelScale);

    std::lock_guard<std::mutex> lock(mutex_);
    for (int ty = layout.minTileY; ty <= layout.maxTileY; ++ty) {
        if (ty < 0 || ty >= layout.maxIndex) {
            continue;
        }
        for (int tx = layout.minTileX; tx <= layout.maxTileX; ++tx) {
            int wrappedX = tx;
            while (wrappedX < 0) {
                wrappedX += layout.maxIndex;
            }
            while (wrappedX >= layout.maxIndex) {
                wrappedX -= layout.maxIndex;
            }

            const TileKey lookup{source, layout.fetchZoom, wrappedX, ty};
            SDL_Texture* texture = nullptr;
            const auto it = cache_.find(lookup);
            if (it != cache_.end()) {
                texture = it->second.texture;
            }

            const SDL_Rect dest{
                mapX + static_cast<int>(tx * kTileSize * layout.pixelScale - layout.topLeftDisplayPx),
                mapY + static_cast<int>(ty * kTileSize * layout.pixelScale - layout.topLeftDisplayPy),
                tilePixelSize,
                tilePixelSize
            };

            if (texture) {
                SDL_RenderCopy(renderer, texture, nullptr, &dest);
            }
        }
    }
}

bool TileMapLayer::hasMissingVisibleTiles(MapSource source, const MapViewState& view, int mapW, int mapH,
    int panOffsetX, int panOffsetY) const {
    if (!mapSourceUsesTiles(source)) {
        return false;
    }

    const TileViewLayout layout = buildTileViewLayout(source, view, mapW, mapH, panOffsetX, panOffsetY);

    std::lock_guard<std::mutex> lock(mutex_);
    for (int ty = layout.minTileY; ty <= layout.maxTileY; ++ty) {
        if (ty < 0 || ty >= layout.maxIndex) {
            continue;
        }
        for (int tx = layout.minTileX; tx <= layout.maxTileX; ++tx) {
            int wrappedX = tx;
            while (wrappedX < 0) {
                wrappedX += layout.maxIndex;
            }
            while (wrappedX >= layout.maxIndex) {
                wrappedX -= layout.maxIndex;
            }

            const TileKey key{source, layout.fetchZoom, wrappedX, ty};
            const auto it = cache_.find(key);
            if (it == cache_.end() || (!it->second.texture && !it->second.loading)) {
                return true;
            }
        }
    }
    return false;
}

int TileMapLayer::pendingCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    int count = 0;
    for (const auto& entry : cache_) {
        if (entry.second.loading) {
            ++count;
        }
    }
    return count;
}

int TileMapLayer::loadedCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    int count = 0;
    for (const auto& entry : cache_) {
        if (entry.second.texture) {
            ++count;
        }
    }
    return count;
}

std::string TileMapLayer::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}
