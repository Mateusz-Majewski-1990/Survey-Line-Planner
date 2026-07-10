#pragma once

#include "MapTypes.h"

#include <functional>
#include <mutex>
#include <string>
#include <vector>

class WmsMapLayer {
public:
    using ReadyCallback = std::function<void(const std::vector<unsigned char>& png, int width, int height)>;

    void requestMap(MapSource source, const MapViewState& view, int pixelWidth, int pixelHeight,
        ReadyCallback onReady);

    bool isLoading() const;
    std::string lastError() const;

private:
    static std::wstring buildUrl(MapSource source, const MapViewState& view, int width, int height);
    void worker(std::wstring url, ReadyCallback onReady);

    mutable std::mutex mutex_;
    bool loading_ = false;
    std::string lastError_;
};
