#pragma once

#include "MapTypes.h"

#include <SDL.h>
#include <map>
#include <mutex>
#include <string>
#include <vector>

class TileMapLayer {
public:
    ~TileMapLayer();
    void clear(SDL_Renderer* renderer);
    void purgeExcept(MapSource source, int zoom, SDL_Renderer* renderer);
    void requestTiles(MapSource source, const MapViewState& view, int mapX, int mapY, int mapW, int mapH,
        int panOffsetX, int panOffsetY);
    void processCompletedTiles(SDL_Renderer* renderer);
    void render(SDL_Renderer* renderer, MapSource source, int mapX, int mapY, int mapW, int mapH,
        const MapViewState& view, int panOffsetX, int panOffsetY);
    bool hasMissingVisibleTiles(MapSource source, const MapViewState& view, int mapW, int mapH,
        int panOffsetX, int panOffsetY) const;
    int pendingCount() const;
    int loadedCount() const;
    std::string lastError() const;

    static double metersPerPixel(int tileZoom, double latitude);
    static void latLonToWorldPx(double lat, double lon, int zoom, double& px, double& py);
    static void worldPxToLatLon(double px, double py, int zoom, double& lat, double& lon);

private:
    struct TileKey {
        MapSource source;
        int z = 0;
        int x = 0;
        int y = 0;
        bool operator<(const TileKey& other) const;
    };

    struct TileEntry {
        SDL_Texture* texture = nullptr;
        bool loading = false;
    };

    static std::string buildTileUrl(MapSource source, int z, int x, int y);
    void fetchTile(TileKey key);

    mutable std::mutex mutex_;
    std::map<TileKey, TileEntry> cache_;
    std::vector<std::pair<TileKey, std::vector<unsigned char>>> completed_;
    std::string lastError_;
    static constexpr int kMaxCacheTiles = 256;
    static constexpr int kMaxConcurrentLoads = 16;
};
