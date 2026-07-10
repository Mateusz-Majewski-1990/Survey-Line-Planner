#include "App.h"

#include "CsvIO.h"
#include "ShpIO.h"
#include "UiStyle.h"
#include "stb_image.h"

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace {
constexpr double kDefaultCenterLat = 53.4285;
constexpr double kDefaultCenterLon = 14.5528;
constexpr int kDefaultUtmZone = 33;
constexpr int kDefaultTileZoom = 12;

std::string narrowFromWide(const wchar_t* wide) {
    if (!wide || wide[0] == L'\0') {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    std::string text(size - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, text.data(), size, nullptr, nullptr);
    return text;
}
}

bool App::usesTileMap() const {
    return mapSourceUsesTiles(mapSource_);
}

void App::startNewDraft() {
    draftLine_ = SurveyLine{0, "", {}};
    editingLineIndex_ = -1;
    std::snprintf(draftNameBuf_, sizeof(draftNameBuf_), "Line %d", nextLineId_);
    parallelNameBuf_[0] = '\0';
}

void App::addFinishedLine(SurveyLine line) {
    line.id = nextLineId_++;
    if (line.name.empty()) {
        line.name = "Line " + std::to_string(line.id);
    }
    finishedLines_.push_back(std::move(line));
    parallelSourceChoice_ = static_cast<int>(finishedLines_.size()) - 1;
}

void App::addParallelLine(SurveyLine line) {
    addFinishedLine(std::move(line));
    lastParallelLineId_ = finishedLines_.back().id;
}

void App::undoLastParallelLine() {
    if (lastParallelLineId_ < 0) {
        statusMessage_ = "No parallel line to undo.";
        return;
    }
    const auto it = std::find_if(finishedLines_.begin(), finishedLines_.end(),
        [this](const SurveyLine& line) { return line.id == lastParallelLineId_; });
    if (it == finishedLines_.end()) {
        lastParallelLineId_ = -1;
        statusMessage_ = "Last parallel line was already removed.";
        return;
    }
    const int removedIndex = static_cast<int>(std::distance(finishedLines_.begin(), it));
    if (editingLineIndex_ == removedIndex) {
        editingLineIndex_ = -1;
        startNewDraft();
    } else if (editingLineIndex_ > removedIndex) {
        --editingLineIndex_;
    }
    if (selectedLineIndex_ == removedIndex) {
        selectedLineIndex_ = -1;
        selectedLineNameBuf_[0] = '\0';
    } else if (selectedLineIndex_ > removedIndex) {
        --selectedLineIndex_;
    }
    statusMessage_ = "Removed parallel line: " + it->name;
    finishedLines_.erase(it);
    lastParallelLineId_ = -1;
    if (parallelSourceChoice_ >= static_cast<int>(finishedLines_.size())) {
        parallelSourceChoice_ = std::max(0, static_cast<int>(finishedLines_.size()) - 1);
    }
}

double App::lineHitThresholdMeters() const {
    const double mpp = TileMapLayer::metersPerPixel(view_.tileZoom, view_.centerLat);
    return std::max(20.0, mpp * 18.0);
}

int App::hitTestLine(const UtmPoint& utm) const {
    const double threshold = lineHitThresholdMeters();
    int bestIndex = -1;
    double bestDist = threshold;
    for (size_t i = 0; i < finishedLines_.size(); ++i) {
        const double dist = SurveyGeometry::distancePointToPolyline(utm, finishedLines_[i].points);
        if (dist < bestDist) {
            bestDist = dist;
            bestIndex = static_cast<int>(i);
        }
    }
    return bestIndex;
}

void App::deleteSelectedLine() {
    if (selectedLineIndex_ < 0 || selectedLineIndex_ >= static_cast<int>(finishedLines_.size())) {
        statusMessage_ = "No line selected.";
        return;
    }
    const std::string removedName = finishedLines_[selectedLineIndex_].name;
    const int removedId = finishedLines_[selectedLineIndex_].id;
    const int removedIndex = selectedLineIndex_;
    finishedLines_.erase(finishedLines_.begin() + removedIndex);
    if (editingLineIndex_ == removedIndex) {
        editingLineIndex_ = -1;
        startNewDraft();
    } else if (editingLineIndex_ > removedIndex) {
        --editingLineIndex_;
    }
    if (lastParallelLineId_ == removedId) {
        lastParallelLineId_ = -1;
    }
    selectedLineIndex_ = -1;
    selectedLineNameBuf_[0] = '\0';
    if (parallelSourceChoice_ >= static_cast<int>(finishedLines_.size())) {
        parallelSourceChoice_ = std::max(0, static_cast<int>(finishedLines_.size()) - 1);
    }
    statusMessage_ = "Deleted line: " + removedName;
}

void App::applySelectedLineRename() {
    if (selectedLineIndex_ < 0 || selectedLineIndex_ >= static_cast<int>(finishedLines_.size())) {
        statusMessage_ = "No line selected.";
        return;
    }
    if (selectedLineNameBuf_[0] == '\0') {
        statusMessage_ = "Line name cannot be empty.";
        return;
    }
    finishedLines_[selectedLineIndex_].name = selectedLineNameBuf_;
    statusMessage_ = "Renamed line to: " + finishedLines_[selectedLineIndex_].name;
}

void App::changeMapSource(MapSource source) {
    tileMap_.clear(renderer_);
    if (wmsTexture_) {
        SDL_DestroyTexture(wmsTexture_);
        wmsTexture_ = nullptr;
    }
    wmsCaptureZoom_ = 0;
    wmsRequestedZoom_ = 0;
    mapSource_ = source;
    mapAttribution_ = mapSourceAttribution(mapSource_);
    lastMapInteractionTick_ = SDL_GetTicks() - kMapRefreshDelayMs;
    mapDirty_ = true;
}

void App::finishDraftLine() {
    if (draftLine_.points.size() < 2) {
        statusMessage_ = "Need at least 2 points to finish a line.";
        return;
    }

    if (editingLineIndex_ >= 0 && editingLineIndex_ < static_cast<int>(finishedLines_.size())) {
        finishedLines_[editingLineIndex_].name = draftNameBuf_[0] != '\0'
            ? draftNameBuf_ : finishedLines_[editingLineIndex_].name;
        finishedLines_[editingLineIndex_].points = draftLine_.points;
        const std::string name = finishedLines_[editingLineIndex_].name;
        parallelSourceChoice_ = editingLineIndex_;
        editingLineIndex_ = -1;
        startNewDraft();
        statusMessage_ = "Line updated: " + name;
        return;
    }

    SurveyLine line;
    line.name = draftNameBuf_[0] != '\0' ? draftNameBuf_ : ("Line " + std::to_string(nextLineId_));
    line.points = draftLine_.points;
    addFinishedLine(std::move(line));
    statusMessage_ = "Line finished: " + finishedLines_.back().name;
    startNewDraft();
}

void App::beginEditingSelectedLine() {
    if (selectedLineIndex_ < 0 || selectedLineIndex_ >= static_cast<int>(finishedLines_.size())) {
        statusMessage_ = "Select a line on the map first.";
        return;
    }
    if (editingLineIndex_ >= 0) {
        statusMessage_ = "Finish or cancel the current edit first.";
        return;
    }
    if (!draftLine_.points.empty()) {
        statusMessage_ = "Finish or clear the current draft first.";
        return;
    }

    editingLineIndex_ = selectedLineIndex_;
    draftLine_ = finishedLines_[editingLineIndex_];
    draftLine_.id = 0;
    std::snprintf(draftNameBuf_, sizeof(draftNameBuf_), "%s", finishedLines_[editingLineIndex_].name.c_str());
    activeTool_ = MapTool::Draw;
    selectedLineIndex_ = -1;
    selectedLineNameBuf_[0] = '\0';
    perpendicularMode_ = false;
    statusMessage_ = "Editing: " + std::string(draftNameBuf_) + " — add points, then Finish line.";
}

const SurveyLine* App::parallelSourceLine() const {
    if (parallelSourceChoice_ >= 0
        && parallelSourceChoice_ < static_cast<int>(finishedLines_.size())) {
        return &finishedLines_[parallelSourceChoice_];
    }
    const int draftIndex = static_cast<int>(finishedLines_.size());
    if (parallelSourceChoice_ == draftIndex && draftLine_.points.size() >= 2) {
        return &draftLine_;
    }
    if (!finishedLines_.empty()) {
        return &finishedLines_.back();
    }
    if (draftLine_.points.size() >= 2) {
        return &draftLine_;
    }
    return nullptr;
}

void App::getViewTopLeftWorldPx(double& topLeftPx, double& topLeftPy) const {
    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);
    double centerPx = 0.0;
    double centerPy = 0.0;
    TileMapLayer::latLonToWorldPx(view_.centerLat, view_.centerLon, view_.tileZoom, centerPx, centerPy);
    topLeftPx = centerPx - mapW / 2.0 - panOffsetPxX_;
    topLeftPy = centerPy - mapH / 2.0 - panOffsetPxY_;
}

bool App::init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        return false;
    }

    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d");
    window_ = SDL_CreateWindow("Survey Line Planner",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        windowWidth_, windowHeight_, SDL_WINDOW_RESIZABLE);
    if (!window_) {
        return false;
    }

    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) {
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    UiStyle::apply(ImGui::GetStyle());
    UiStyle::loadSegoeFont(io);
    ImGui_ImplSDL2_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer2_Init(renderer_);

    coords_.setZone(utmZone_, northern_);
    mapAttribution_ = mapSourceAttribution(mapSource_);
    finishedLines_.clear();
    startNewDraft();
    resetViewForSource();
    statusMessage_ = "Click on the map to add survey line points.";
    lastMapInteractionTick_ = SDL_GetTicks() - kMapRefreshDelayMs;
    mapDirty_ = true;
    return true;
}

void App::shutdown() {
    tileMap_.clear(renderer_);
    if (wmsTexture_) {
        SDL_DestroyTexture(wmsTexture_);
        wmsTexture_ = nullptr;
    }
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    if (renderer_) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();
}

void App::resetViewForSource() {
    switch (mapSource_) {
    case MapSource::SatelliteEox:
    case MapSource::SatelliteEsri:
    case MapSource::OsmStandard:
        view_.centerLat = kDefaultCenterLat;
        view_.centerLon = kDefaultCenterLon;
        view_.tileZoom = kDefaultTileZoom;
        utmZone_ = kDefaultUtmZone;
        break;
    case MapSource::EmodnetBathymetry:
        view_.centerLat = kDefaultCenterLat;
        view_.centerLon = kDefaultCenterLon;
        view_.tileZoom = 11;
        utmZone_ = kDefaultUtmZone;
        break;
    case MapSource::NoaaCharts:
        view_.centerLat = 29.90;
        view_.centerLon = -81.30;
        view_.tileZoom = 12;
        utmZone_ = 17;
        break;
    }
    mapAttribution_ = mapSourceAttribution(mapSource_);
    coords_.setZone(utmZone_, northern_);
    panOffsetPxX_ = 0;
    panOffsetPxY_ = 0;
    mapDirty_ = true;
}

void App::zoomMap(bool zoomIn) {
    const int oldZoom = view_.tileZoom;
    if (zoomIn) {
        view_.tileZoom = std::min(kMaxTileZoom, view_.tileZoom + 1);
    } else {
        view_.tileZoom = std::max(kMinTileZoom, view_.tileZoom - 1);
    }
    panOffsetPxX_ = 0;
    panOffsetPxY_ = 0;

    if (usesTileMap()) {
        const int oldFetchZoom = std::min(oldZoom, mapSourceMaxNativeZoom(mapSource_));
        const int newFetchZoom = std::min(view_.tileZoom, mapSourceMaxNativeZoom(mapSource_));
        const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
        const int mapH = std::max(64, windowHeight_);
        if (newFetchZoom != oldFetchZoom) {
            tileMap_.purgeExcept(mapSource_, newFetchZoom, renderer_);
            tileMap_.requestTiles(mapSource_, view_, kSidebarWidth, 0, mapW, mapH, 0, 0);
            mapDirty_ = tileMap_.hasMissingVisibleTiles(mapSource_, view_, mapW, mapH, 0, 0);
        }
        return;
    }

    const int nativeMax = mapSourceMaxNativeZoom(mapSource_);
    if (wmsTexture_ && view_.tileZoom > nativeMax && view_.tileZoom >= oldZoom) {
        return;
    }

    lastMapInteractionTick_ = SDL_GetTicks();
    mapDirty_ = true;
}

void App::commitPanOffset() {
    if (panOffsetPxX_ == 0 && panOffsetPxY_ == 0) {
        return;
    }
    double topLeftPx = 0.0;
    double topLeftPy = 0.0;
    getViewTopLeftWorldPx(topLeftPx, topLeftPy);
    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);
    const double centerPx = topLeftPx + mapW / 2.0;
    const double centerPy = topLeftPy + mapH / 2.0;
    TileMapLayer::worldPxToLatLon(centerPx, centerPy, view_.tileZoom, view_.centerLat, view_.centerLon);
    panOffsetPxX_ = 0;
    panOffsetPxY_ = 0;
    lastMapInteractionTick_ = SDL_GetTicks();
    mapDirty_ = true;
}

namespace {
enum ClipCode {
    ClipInside = 0,
    ClipLeft = 1,
    ClipRight = 2,
    ClipBottom = 4,
    ClipTop = 8
};

int clipOutCode(float x, float y, float xmin, float ymin, float xmax, float ymax) {
    int code = ClipInside;
    if (x < xmin) {
        code |= ClipLeft;
    } else if (x > xmax) {
        code |= ClipRight;
    }
    if (y < ymin) {
        code |= ClipBottom;
    } else if (y > ymax) {
        code |= ClipTop;
    }
    return code;
}

bool clipSegmentToRect(float& x0, float& y0, float& x1, float& y1,
    float xmin, float ymin, float xmax, float ymax) {
    int out0 = clipOutCode(x0, y0, xmin, ymin, xmax, ymax);
    int out1 = clipOutCode(x1, y1, xmin, ymin, xmax, ymax);

    while (true) {
        if (!(out0 | out1)) {
            return true;
        }
        if (out0 & out1) {
            return false;
        }

        const int out = out0 ? out0 : out1;
        float x = 0.0f;
        float y = 0.0f;
        const float dx = x1 - x0;
        const float dy = y1 - y0;

        if (out & ClipTop) {
            if (std::abs(dy) < 1e-6f) {
                return false;
            }
            x = x0 + dx * (ymax - y0) / dy;
            y = ymax;
        } else if (out & ClipBottom) {
            if (std::abs(dy) < 1e-6f) {
                return false;
            }
            x = x0 + dx * (ymin - y0) / dy;
            y = ymin;
        } else if (out & ClipRight) {
            if (std::abs(dx) < 1e-6f) {
                return false;
            }
            y = y0 + dy * (xmax - x0) / dx;
            x = xmax;
        } else if (out & ClipLeft) {
            if (std::abs(dx) < 1e-6f) {
                return false;
            }
            y = y0 + dy * (xmin - x0) / dx;
            x = xmin;
        }

        if (out == out0) {
            x0 = x;
            y0 = y;
            out0 = clipOutCode(x0, y0, xmin, ymin, xmax, ymax);
        } else {
            x1 = x;
            y1 = y;
            out1 = clipOutCode(x1, y1, xmin, ymin, xmax, ymax);
        }
    }
}
}

bool App::utmToScreen(const UtmPoint& utm, float& sx, float& sy) const {
    utmToScreenRaw(utm, sx, sy);
    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);
    return sx >= kSidebarWidth && sx < kSidebarWidth + mapW && sy >= 0 && sy < mapH;
}

void App::utmToScreenRaw(const UtmPoint& utm, float& sx, float& sy) const {
    const Wgs84Point wgs = coords_.utmToWgs84(utm);
    double worldPx = 0.0;
    double worldPy = 0.0;
    TileMapLayer::latLonToWorldPx(wgs.lat, wgs.lon, view_.tileZoom, worldPx, worldPy);

    double topLeftPx = 0.0;
    double topLeftPy = 0.0;
    getViewTopLeftWorldPx(topLeftPx, topLeftPy);

    sx = static_cast<float>(kSidebarWidth + (worldPx - topLeftPx));
    sy = static_cast<float>(worldPy - topLeftPy);
}

bool App::clipSegmentToMap(float& x0, float& y0, float& x1, float& y1) const {
    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);
    return clipSegmentToRect(x0, y0, x1, y1,
        static_cast<float>(kSidebarWidth), 0.0f,
        static_cast<float>(kSidebarWidth + mapW - 1), static_cast<float>(mapH - 1));
}

bool App::screenToUtm(int sx, int sy, UtmPoint& out) const {
    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);
    if (sx < kSidebarWidth || sy < 0 || sy >= mapH) {
        return false;
    }

    double topLeftPx = 0.0;
    double topLeftPy = 0.0;
    getViewTopLeftWorldPx(topLeftPx, topLeftPy);

    const double worldPx = topLeftPx + (sx - kSidebarWidth);
    const double worldPy = topLeftPy + sy;
    double lat = 0.0;
    double lon = 0.0;
    TileMapLayer::worldPxToLatLon(worldPx, worldPy, view_.tileZoom, lat, lon);
    out = coords_.wgs84ToUtm({lat, lon});
    return true;
}

void App::requestMapRefresh() {
    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);

    if (usesTileMap()) {
        tileMap_.requestTiles(mapSource_, view_, kSidebarWidth, 0, mapW, mapH, panOffsetPxX_, panOffsetPxY_);
        mapDirty_ = tileMap_.hasMissingVisibleTiles(mapSource_, view_, mapW, mapH, panOffsetPxX_, panOffsetPxY_);
        return;
    }

    if (wms_.isLoading()) {
        return;
    }

    const int nativeMax = mapSourceMaxNativeZoom(mapSource_);
    const int fetchZoom = std::min(view_.tileZoom, nativeMax);
    if (wmsTexture_ && view_.tileZoom > fetchZoom && wmsCaptureZoom_ >= nativeMax) {
        mapDirty_ = false;
        return;
    }

    MapViewState fetchView = view_;
    fetchView.tileZoom = fetchZoom;
    wmsRequestedZoom_ = fetchZoom;
    wms_.requestMap(mapSource_, fetchView, mapW, mapH, [this](const std::vector<unsigned char>& png, int, int) {
        std::lock_guard<std::mutex> lock(pendingWmsMutex_);
        pendingWmsPng_ = png;
        pendingWmsImage_ = true;
    });
    mapDirty_ = false;
}

void App::onWmsImageReady(const std::vector<unsigned char>& png) {
    if (png.empty()) {
        statusMessage_ = "Map download failed";
        if (!wms_.lastError().empty()) {
            statusMessage_ += ": " + wms_.lastError();
        }
        return;
    }

    int w = 0;
    int h = 0;
    int comp = 0;
    unsigned char* pixels = stbi_load_from_memory(png.data(), static_cast<int>(png.size()), &w, &h, &comp, 4);
    if (!pixels) {
        statusMessage_ = "Failed to decode WMS image";
        return;
    }

    if (wmsTexture_) {
        SDL_DestroyTexture(wmsTexture_);
        wmsTexture_ = nullptr;
    }

    wmsTexture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!wmsTexture_) {
        stbi_image_free(pixels);
        statusMessage_ = std::string("SDL_CreateTexture failed: ") + SDL_GetError();
        return;
    }

    SDL_UpdateTexture(wmsTexture_, nullptr, pixels, w * 4);
    stbi_image_free(pixels);
    wmsCaptureZoom_ = wmsRequestedZoom_;
    statusMessage_ = "Map updated.";
}

bool App::openCsvFile(std::string& path) {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"CSV Files\0*.csv\0All Files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = L"csv";
    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    path = narrowFromWide(file);
    return true;
}

bool App::saveCsvFile(std::string& path) {
    wchar_t file[MAX_PATH] = L"survey_lines.csv";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"CSV Files\0*.csv\0All Files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT;
    ofn.lpstrDefExt = L"csv";
    if (!GetSaveFileNameW(&ofn)) {
        return false;
    }
    path = narrowFromWide(file);
    return true;
}

bool App::saveShpFile(std::string& path) {
    wchar_t file[MAX_PATH] = L"survey_lines.shp";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"Shapefile\0*.shp\0All Files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT;
    ofn.lpstrDefExt = L"shp";
    if (!GetSaveFileNameW(&ofn)) {
        return false;
    }
    path = narrowFromWide(file);
    return true;
}

void App::processEvents() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL2_ProcessEvent(&event);
        if (event.type == SDL_QUIT) {
            running_ = false;
        }
        if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
            windowWidth_ = event.window.data1;
            windowHeight_ = event.window.data2;
            mapDirty_ = true;
        }

        if (event.type == SDL_MOUSEWHEEL && event.wheel.y != 0) {
            int wheelMouseX = 0;
            int wheelMouseY = 0;
            SDL_GetMouseState(&wheelMouseX, &wheelMouseY);
            const bool wheelOverMap = wheelMouseX >= kSidebarWidth && wheelMouseY >= 0
                && wheelMouseY < windowHeight_;
            if (wheelOverMap) {
                zoomMap(event.wheel.y > 0);
            }
        }

        const int mouseX = event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP
            ? event.button.x : event.motion.x;
        const int mouseY = event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP
            ? event.button.y : event.motion.y;
        const bool overMap = mouseX >= kSidebarWidth && mouseY >= 0
            && mouseY < windowHeight_ && !ImGui::GetIO().WantCaptureMouse;

        if (event.type == SDL_MOUSEMOTION) {
            UtmPoint utm;
            if (screenToUtm(mouseX, mouseY, utm)) {
                cursorUtm_ = utm;
                hasCursorUtm_ = true;
            } else {
                hasCursorUtm_ = false;
            }
            if (panning_ && overMap) {
                panOffsetPxX_ += event.motion.xrel;
                panOffsetPxY_ += event.motion.yrel;
                if (usesTileMap()) {
                    tileMap_.requestTiles(mapSource_, view_, kSidebarWidth, 0,
                        std::max(64, windowWidth_ - kSidebarWidth), std::max(64, windowHeight_),
                        panOffsetPxX_, panOffsetPxY_);
                }
            }
        }

        if (overMap && event.type == SDL_MOUSEBUTTONDOWN) {
            if (event.button.button == SDL_BUTTON_RIGHT) {
                panning_ = true;
            } else if (event.button.button == SDL_BUTTON_LEFT) {
                UtmPoint utm;
                if (screenToUtm(mouseX, mouseY, utm)) {
                    if (activeTool_ == MapTool::Select) {
                        selectedLineIndex_ = hitTestLine(utm);
                        if (selectedLineIndex_ >= 0) {
                            std::snprintf(selectedLineNameBuf_, sizeof(selectedLineNameBuf_), "%s",
                                finishedLines_[selectedLineIndex_].name.c_str());
                            statusMessage_ = "Selected: " + finishedLines_[selectedLineIndex_].name;
                        } else {
                            selectedLineNameBuf_[0] = '\0';
                            statusMessage_ = "No line at click position.";
                        }
                    } else {
                        if (perpendicularMode_ && draftLine_.points.size() >= 2) {
                            const auto& prev = draftLine_.points.back();
                            const auto& prevPrev = draftLine_.points[draftLine_.points.size() - 2];
                            utm = SurveyGeometry::perpendicularSnapPoint(prevPrev, prev, utm);
                            perpendicularMode_ = false;
                        } else if (perpendicularMode_ && draftLine_.points.size() < 2) {
                            statusMessage_ = "Need at least 2 points before perpendicular snap.";
                        }
                        draftLine_.points.push_back(utm);
                        std::ostringstream oss;
                        oss << "Added point #" << draftLine_.points.size()
                            << " at " << CoordinateSystem::formatUtm(utm, utmZone_, northern_);
                        statusMessage_ = oss.str();
                    }
                }
            }
        }

        if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_RIGHT) {
            panning_ = false;
            commitPanOffset();
        }
    }
}

void App::update() {
    tileMap_.processCompletedTiles(renderer_);

    {
        std::lock_guard<std::mutex> lock(pendingWmsMutex_);
        if (pendingWmsImage_) {
            onWmsImageReady(pendingWmsPng_);
            pendingWmsImage_ = false;
            pendingWmsPng_.clear();
        }
    }

    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);

    if (usesTileMap()) {
        if (tileMap_.hasMissingVisibleTiles(mapSource_, view_, mapW, mapH, panOffsetPxX_, panOffsetPxY_)) {
            tileMap_.requestTiles(mapSource_, view_, kSidebarWidth, 0, mapW, mapH, panOffsetPxX_, panOffsetPxY_);
        }
    }

    if (mapDirty_ && !wms_.isLoading()) {
        if (usesTileMap()) {
            requestMapRefresh();
        } else {
            const Uint32 now = SDL_GetTicks();
            if (now - lastMapInteractionTick_ >= kMapRefreshDelayMs) {
                requestMapRefresh();
            }
        }
    }
}

void App::renderMapArea() {
    const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
    const int mapH = std::max(64, windowHeight_);
    SDL_Rect mapRect{kSidebarWidth, 0, mapW, mapH};
    SDL_SetRenderDrawColor(renderer_, 20, 30, 45, 255);
    SDL_RenderFillRect(renderer_, &mapRect);

    if (usesTileMap()) {
        tileMap_.render(renderer_, mapSource_, kSidebarWidth, 0, mapW, mapH, view_, panOffsetPxX_, panOffsetPxY_);
    } else if (wmsTexture_) {
        const int overzoom = view_.tileZoom - wmsCaptureZoom_;
        if (overzoom > 0) {
            const float scale = static_cast<float>(std::ldexp(1.0, overzoom));
            const int destW = static_cast<int>(mapW * scale);
            const int destH = static_cast<int>(mapH * scale);
            const SDL_Rect dest{
                kSidebarWidth + (mapW - destW) / 2 + panOffsetPxX_,
                (mapH - destH) / 2 + panOffsetPxY_,
                destW,
                destH
            };
            SDL_RenderCopy(renderer_, wmsTexture_, nullptr, &dest);
        } else {
            const SDL_Rect dest{kSidebarWidth + panOffsetPxX_, panOffsetPxY_, mapW, mapH};
            SDL_RenderCopy(renderer_, wmsTexture_, nullptr, &dest);
        }
    }

    auto drawLine = [&](const std::vector<UtmPoint>& points, Uint8 r, Uint8 g, Uint8 b) {
        if (points.size() < 2) {
            return;
        }
        SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
        for (size_t i = 1; i < points.size(); ++i) {
            float x0 = 0.0f;
            float y0 = 0.0f;
            float x1 = 0.0f;
            float y1 = 0.0f;
            utmToScreenRaw(points[i - 1], x0, y0);
            utmToScreenRaw(points[i], x1, y1);
            if (clipSegmentToMap(x0, y0, x1, y1)) {
                SDL_RenderDrawLine(renderer_, static_cast<int>(x0), static_cast<int>(y0),
                    static_cast<int>(x1), static_cast<int>(y1));
            }
        }
    };

    for (size_t i = 0; i < finishedLines_.size(); ++i) {
        if (static_cast<int>(i) == editingLineIndex_) {
            continue;
        }
        const auto& line = finishedLines_[i];
        const bool selected = activeTool_ == MapTool::Select && static_cast<int>(i) == selectedLineIndex_;
        if (selected) {
            drawLine(line.points, 255, 220, 60);
        } else {
            drawLine(line.points, 80, 200, 255);
        }
    }
    drawLine(draftLine_.points, 255, 80, 80);

    renderDraftSegmentPreview();

    for (size_t i = 0; i < finishedLines_.size(); ++i) {
        if (static_cast<int>(i) == editingLineIndex_) {
            continue;
        }
        const auto& line = finishedLines_[i];
        const bool selected = activeTool_ == MapTool::Select && static_cast<int>(i) == selectedLineIndex_;
        for (const auto& pt : line.points) {
            float sx, sy;
            if (utmToScreen(pt, sx, sy)) {
                if (selected) {
                    SDL_SetRenderDrawColor(renderer_, 255, 220, 60, 255);
                    SDL_Rect dot{static_cast<int>(sx) - 5, static_cast<int>(sy) - 5, 10, 10};
                    SDL_RenderFillRect(renderer_, &dot);
                } else {
                    SDL_SetRenderDrawColor(renderer_, 80, 200, 255, 255);
                    SDL_Rect dot{static_cast<int>(sx) - 3, static_cast<int>(sy) - 3, 6, 6};
                    SDL_RenderFillRect(renderer_, &dot);
                }
            }
        }
    }
    for (const auto& pt : draftLine_.points) {
        float sx, sy;
        if (utmToScreen(pt, sx, sy)) {
            SDL_SetRenderDrawColor(renderer_, 255, 220, 60, 255);
            SDL_Rect dot{static_cast<int>(sx) - 4, static_cast<int>(sy) - 4, 8, 8};
            SDL_RenderFillRect(renderer_, &dot);
        }
    }

    SDL_SetRenderDrawColor(renderer_, 48, 52, 58, 255);
    SDL_RenderDrawLine(renderer_, kSidebarWidth, 0, kSidebarWidth, mapH);
}

void App::renderUi() {
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(kSidebarWidth), static_cast<float>(windowHeight_)), ImGuiCond_Always);
    ImGui::Begin("Tools", nullptr,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

    UiStyle::appTitle("Survey Line Planner", "v0.5.0", "Mateusz Majewski");

    if (UiStyle::beginSection("MapSection", "MAP", sectionMapExpanded_, false)) {
        const char* sources[] = {
            mapSourceLabel(MapSource::SatelliteEsri),
            mapSourceLabel(MapSource::SatelliteEox),
            mapSourceLabel(MapSource::OsmStandard),
            mapSourceLabel(MapSource::EmodnetBathymetry),
            mapSourceLabel(MapSource::NoaaCharts)
        };
        constexpr MapSource sourceOrder[] = {
            MapSource::SatelliteEsri,
            MapSource::SatelliteEox,
            MapSource::OsmStandard,
            MapSource::EmodnetBathymetry,
            MapSource::NoaaCharts
        };
        int sourceIndex = 0;
        for (int i = 0; i < 5; ++i) {
            if (sourceOrder[i] == mapSource_) {
                sourceIndex = i;
                break;
            }
        }
        UiStyle::fieldLabel("Basemap");
        ImGui::SetNextItemWidth(UiStyle::fieldWidth());
        if (ImGui::Combo("##Basemap", &sourceIndex, sources, 5)) {
            changeMapSource(sourceOrder[sourceIndex]);
        }

        const int mapW = std::max(64, windowWidth_ - kSidebarWidth);
        const double mpp = TileMapLayer::metersPerPixel(view_.tileZoom, view_.centerLat);
        const int nativeMax = mapSourceMaxNativeZoom(mapSource_);
        if (view_.tileZoom > nativeMax) {
            ImGui::Text("Zoom: %d (over +%d)  |  ~%.0f m/px", view_.tileZoom, view_.tileZoom - nativeMax, mpp);
        } else {
            ImGui::Text("Zoom: %d  |  ~%.0f m/px", view_.tileZoom, mpp);
        }
        ImGui::Text("View: ~%.1f x %.1f km", mapW * mpp / 1000.0, windowHeight_ * mpp / 1000.0);
        if (usesTileMap()) {
            ImGui::TextDisabled("Tiles: %d loaded, %d loading", tileMap_.loadedCount(), tileMap_.pendingCount());
        }
        if (ImGui::Button("Reset view")) {
            resetViewForSource();
            lastMapInteractionTick_ = SDL_GetTicks() - kMapRefreshDelayMs;
            mapDirty_ = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Refresh map")) {
            tileMap_.clear(renderer_);
            lastMapInteractionTick_ = SDL_GetTicks() - kMapRefreshDelayMs;
            mapDirty_ = true;
        }
        ImGui::Spacing();
        UiStyle::fieldLabel("UTM zone");
        const float utmBtnW = 28.0f;
        if (ImGui::Button("-##UtmDec", ImVec2(utmBtnW, 0))) {
            utmZone_ = std::max(1, utmZone_ - 1);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(UiStyle::narrowFieldWidth());
        ImGui::InputInt("##UtmZone", &utmZone_, 0, 0);
        utmZone_ = std::clamp(utmZone_, 1, 60);
        ImGui::SameLine();
        if (ImGui::Button("+##UtmInc", ImVec2(utmBtnW, 0))) {
            utmZone_ = std::min(60, utmZone_ + 1);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Northern hemisphere", &northern_);
        coords_.setZone(utmZone_, northern_);
    }
    UiStyle::endSection();

    if (UiStyle::beginSection("DrawingSection", "DRAWING TOOLS", sectionDrawingExpanded_)) {
        if (ImGui::RadioButton("Draw line", activeTool_ == MapTool::Draw)) {
            activeTool_ = MapTool::Draw;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Select line", activeTool_ == MapTool::Select)) {
            activeTool_ = MapTool::Select;
        }
        ImGui::Spacing();

        if (activeTool_ == MapTool::Draw) {
            if (editingLineIndex_ >= 0) {
                ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.45f, 1.0f), "Editing existing line");
            }
            UiStyle::fieldLabel("Line name");
            ImGui::SetNextItemWidth(UiStyle::fieldWidth());
            ImGui::InputText("##DraftLineName", draftNameBuf_, sizeof(draftNameBuf_));
            ImGui::Text("Points: %zu  |  Length: %.1f m",
                draftLine_.points.size(), SurveyGeometry::polylineLength(draftLine_.points));

            const bool canPerp = draftLine_.points.size() >= 2;
            if (!canPerp) {
                ImGui::BeginDisabled();
            }
            ImGui::Checkbox("Perpendicular next point", &perpendicularMode_);
            if (!canPerp) {
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip("Need at least 2 points in the draft line.");
                }
            }

            const bool canFinish = draftLine_.points.size() >= 2;
            if (!canFinish) {
                ImGui::BeginDisabled();
            }
            if (ImGui::Button(editingLineIndex_ >= 0 ? "Save changes" : "Finish line", ImVec2(118, 0))) {
                finishDraftLine();
            }
            if (!canFinish) {
                ImGui::EndDisabled();
            }
            ImGui::SameLine();
            if (ImGui::Button("Undo point") && !draftLine_.points.empty()) {
                draftLine_.points.pop_back();
                perpendicularMode_ = false;
            }
            ImGui::SameLine();
            if (ImGui::Button(editingLineIndex_ >= 0 ? "Cancel edit" : "Clear draft")) {
                if (editingLineIndex_ >= 0) {
                    editingLineIndex_ = -1;
                    startNewDraft();
                    statusMessage_ = "Edit cancelled.";
                } else {
                    draftLine_.points.clear();
                    perpendicularMode_ = false;
                }
            }
        } else {
            if (selectedLineIndex_ >= 0 && selectedLineIndex_ < static_cast<int>(finishedLines_.size())) {
                const auto& selected = finishedLines_[selectedLineIndex_];
                ImGui::Text("Selected: %s", selected.name.c_str());
                ImGui::Text("Points: %zu  |  Length: %.1f m",
                    selected.points.size(), SurveyGeometry::polylineLength(selected.points));
                UiStyle::fieldLabel("New name");
                ImGui::SetNextItemWidth(UiStyle::fieldWidth());
                ImGui::InputText("##SelectedLineName", selectedLineNameBuf_, sizeof(selectedLineNameBuf_));
                if (ImGui::Button("Edit line", ImVec2(90, 0))) {
                    beginEditingSelectedLine();
                }
                ImGui::SameLine();
                if (ImGui::Button("Apply name", ImVec2(90, 0))) {
                    applySelectedLineRename();
                }
                if (ImGui::Button("Delete line", ImVec2(-1, 0))) {
                    deleteSelectedLine();
                }
            } else {
                ImGui::TextDisabled("Click a finished line on the map");
            }
        }
        ImGui::TextDisabled("Finished lines: %zu", finishedLines_.size());
    }
    UiStyle::endSection();

    if (UiStyle::beginSection("ParallelSection", "PARALLEL LINES", sectionParallelExpanded_)) {
        std::vector<std::string> sourceLabels;
        sourceLabels.reserve(finishedLines_.size() + 1);
        for (const auto& line : finishedLines_) {
            sourceLabels.push_back(line.name);
        }
        const bool draftIsSource = draftLine_.points.size() >= 2;
        if (draftIsSource) {
            sourceLabels.push_back(std::string("(current draft)"));
        }
        if (!sourceLabels.empty()) {
            std::vector<const char*> sourceItems;
            sourceItems.reserve(sourceLabels.size());
            for (const auto& label : sourceLabels) {
                sourceItems.push_back(label.c_str());
            }
            parallelSourceChoice_ = std::clamp(parallelSourceChoice_, 0, static_cast<int>(sourceItems.size()) - 1);
            UiStyle::fieldLabel("Source line");
            ImGui::SetNextItemWidth(UiStyle::fieldWidth());
            ImGui::Combo("##ParallelSource", &parallelSourceChoice_, sourceItems.data(), static_cast<int>(sourceItems.size()));
        } else {
            ImGui::TextDisabled("No source line yet");
        }

        UiStyle::fieldLabel("Offset (m)");
        ImGui::SetNextItemWidth(UiStyle::fieldWidth());
        ImGui::InputFloat("##ParallelOffset", &offsetMeters_, 10.0f, 50.0f, "%.1f");
        const SurveyLine* sourceLine = parallelSourceLine();
        if (sourceLine && parallelNameBuf_[0] == '\0') {
            std::snprintf(parallelNameBuf_, sizeof(parallelNameBuf_), "%s +%.0fm",
                sourceLine->name.c_str(), offsetMeters_);
        }
        UiStyle::fieldLabel("Line name");
        ImGui::SetNextItemWidth(UiStyle::fieldWidth());
        ImGui::InputText("##ParallelLineName", parallelNameBuf_, sizeof(parallelNameBuf_));
        const bool canParallel = sourceLine && sourceLine->points.size() >= 2;
        if (!canParallel) {
            ImGui::BeginDisabled();
        }
        if (ImGui::Button("Create parallel", ImVec2(130, 0)) && canParallel) {
            SurveyLine parallel;
            parallel.name = parallelNameBuf_[0] != '\0' ? parallelNameBuf_
                : (sourceLine->name + " +" + std::to_string(static_cast<int>(offsetMeters_)) + "m");
            parallel.points = SurveyGeometry::offsetPolyline(sourceLine->points, offsetMeters_);
            addParallelLine(std::move(parallel));
            parallelNameBuf_[0] = '\0';
            statusMessage_ = "Parallel line created: " + finishedLines_.back().name;
        }
        if (!canParallel) {
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (ImGui::Button("Undo parallel") && lastParallelLineId_ >= 0) {
            undoLastParallelLine();
        }
    }
    UiStyle::endSection();

    if (UiStyle::beginSection("ProjectSection", "PROJECT", sectionProjectExpanded_)) {
        const float projectBtnW = 97.0f;
        if (ImGui::Button("Export CSV", ImVec2(projectBtnW, 0))) {
            std::string path;
            if (saveCsvFile(path)) {
                std::vector<SurveyLine> all = finishedLines_;
                if (!draftLine_.points.empty()) {
                    SurveyLine draftExport;
                    draftExport.id = nextLineId_;
                    draftExport.name = draftNameBuf_[0] != '\0' ? draftNameBuf_ : "Draft";
                    draftExport.points = draftLine_.points;
                    all.push_back(draftExport);
                }
                std::string error;
                if (CsvIO::exportLines(all, utmZone_, northern_, path, error)) {
                    statusMessage_ = "Exported: " + path;
                } else {
                    statusMessage_ = error;
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Export SHP", ImVec2(projectBtnW, 0))) {
            std::string path;
            if (saveShpFile(path)) {
                std::vector<SurveyLine> all = finishedLines_;
                if (!draftLine_.points.empty()) {
                    SurveyLine draftExport;
                    draftExport.id = nextLineId_;
                    draftExport.name = draftNameBuf_[0] != '\0' ? draftNameBuf_ : "Draft";
                    draftExport.points = draftLine_.points;
                    all.push_back(draftExport);
                }
                std::string error;
                if (ShpIO::exportLines(all, utmZone_, northern_, path, error)) {
                    const std::string base = path;
                    const auto dot = base.find_last_of('.');
                    const std::string stem = dot == std::string::npos ? base : base.substr(0, dot);
                    statusMessage_ = "Exported: " + stem + "_lines.shp, " + stem + "_points.shp";
                } else {
                    statusMessage_ = error;
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Import CSV", ImVec2(projectBtnW, 0))) {
            std::string path;
            if (openCsvFile(path)) {
                std::vector<SurveyLine> imported;
                std::string error;
                if (CsvIO::importLines(imported, utmZone_, northern_, path, error) && !imported.empty()) {
                    finishedLines_ = std::move(imported);
                    for (const auto& line : finishedLines_) {
                        nextLineId_ = std::max(nextLineId_, line.id + 1);
                    }
                    startNewDraft();
                    parallelSourceChoice_ = static_cast<int>(finishedLines_.size()) - 1;
                    selectedLineIndex_ = -1;
                    selectedLineNameBuf_[0] = '\0';
                    lastParallelLineId_ = -1;
                    coords_.setZone(utmZone_, northern_);
                    statusMessage_ = "Imported: " + path;
                } else {
                    statusMessage_ = error.empty() ? "Import failed" : error;
                }
            }
        }
        if (ImGui::Button("Clear all lines")) {
            finishedLines_.clear();
            parallelSourceChoice_ = 0;
            parallelNameBuf_[0] = '\0';
            selectedLineIndex_ = -1;
            selectedLineNameBuf_[0] = '\0';
            lastParallelLineId_ = -1;
            statusMessage_ = "All finished lines cleared.";
        }
    }
    UiStyle::endSection();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextWrapped("%s", statusMessage_.c_str());
    ImGui::Spacing();
    ImGui::TextDisabled("%s", mapAttribution_.c_str());
    ImGui::TextDisabled("Draw: L-click | Select: L-click line | Pan: R-drag | Zoom: scroll");

    ImGui::End();
    renderCursorOverlay();
    renderLineLabels();
    renderDraftSegmentPreview();
    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer_);
}

void App::renderDraftSegmentPreview() const {
    if (activeTool_ != MapTool::Draw || draftLine_.points.empty() || !hasCursorUtm_) {
        return;
    }

    UtmPoint endPoint = cursorUtm_;
    if (perpendicularMode_ && draftLine_.points.size() >= 2) {
        const auto& prevPrev = draftLine_.points[draftLine_.points.size() - 2];
        const auto& prev = draftLine_.points.back();
        endPoint = SurveyGeometry::perpendicularSnapPoint(prevPrev, prev, cursorUtm_);
    }

    const UtmPoint& last = draftLine_.points.back();
    float lastSx = 0.0f;
    float lastSy = 0.0f;
    float endSx = 0.0f;
    float endSy = 0.0f;
    utmToScreenRaw(last, lastSx, lastSy);
    utmToScreenRaw(endPoint, endSx, endSy);
    if (!clipSegmentToMap(lastSx, lastSy, endSx, endSy)) {
        return;
    }

    ImDrawList* draw = ImGui::GetForegroundDrawList();
    draw->AddLine(ImVec2(lastSx, lastSy), ImVec2(endSx, endSy), IM_COL32(0, 210, 225, 230), 2.0f);

    const double segLen = SurveyGeometry::segmentLength(last, endPoint);
    char lengthText[48];
    std::snprintf(lengthText, sizeof(lengthText), "%.1f m", segLen);

    const float midSx = (lastSx + endSx) * 0.5f;
    const float midSy = (lastSy + endSy) * 0.5f;
    const ImVec2 textPos(midSx + 10.0f, midSy - 18.0f);
    const ImVec2 textSize = ImGui::CalcTextSize(lengthText);
    draw->AddRectFilled(
        ImVec2(textPos.x - 4.0f, textPos.y - 2.0f),
        ImVec2(textPos.x + textSize.x + 4.0f, textPos.y + textSize.y + 2.0f),
        IM_COL32(10, 18, 28, 200), 3.0f);
    draw->AddText(ImVec2(textPos.x + 1.0f, textPos.y + 1.0f), IM_COL32(0, 0, 0, 200), lengthText);
    draw->AddText(textPos, IM_COL32(120, 240, 255, 255), lengthText);
    draw->AddCircleFilled(ImVec2(endSx, endSy), 5.0f, IM_COL32(0, 210, 225, 220));
}

void App::renderCursorOverlay() const {
    constexpr float padX = 10.0f;
    constexpr float padY = 8.0f;

    char eastingText[40] = "E  —";
    char northingText[40] = "N  —";
    if (hasCursorUtm_) {
        std::snprintf(eastingText, sizeof(eastingText), "E %.1f", cursorUtm_.easting);
        std::snprintf(northingText, sizeof(northingText), "N %.1f", cursorUtm_.northing);
    }

    const ImVec2 titleSize = ImGui::CalcTextSize("CURSOR");
    const ImVec2 eastSize = ImGui::CalcTextSize(eastingText);
    const ImVec2 northSize = ImGui::CalcTextSize(northingText);
    const float contentW = std::max({titleSize.x, eastSize.x, northSize.x});
    const float boxW = contentW + padX * 2.0f;
    const float boxH = titleSize.y + eastSize.y + northSize.y + padY * 2.0f + 8.0f;

    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(windowWidth_) - boxW - 12.0f,
            static_cast<float>(windowHeight_) - boxH - 12.0f),
        ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(boxW, boxH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padX, padY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 2.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.14f, 0.14f, 0.16f, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.30f, 0.30f, 0.34f, 0.85f));
    ImGui::Begin("CursorOverlay", nullptr,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse
            | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav
            | ImGuiWindowFlags_NoInputs);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.78f, 1.0f, 1.0f));
    ImGui::TextUnformatted("CURSOR");
    ImGui::PopStyleColor();
    if (hasCursorUtm_) {
        ImGui::TextUnformatted(eastingText);
        ImGui::TextUnformatted(northingText);
    } else {
        ImGui::TextDisabled("over map");
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}

void App::renderLineLabels() const {
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    const auto drawLabel = [&](const SurveyLine& line, ImU32 color) {
        if (line.points.size() < 2 || line.name.empty()) {
            return;
        }
        const UtmPoint labelUtm = SurveyGeometry::polylineLabelPoint(line.points);
        float sx = 0.0f;
        float sy = 0.0f;
        if (!utmToScreen(labelUtm, sx, sy)) {
            return;
        }
        const ImVec2 pos(sx + 8.0f, sy - 10.0f);
        draw->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 220), line.name.c_str());
        draw->AddText(pos, color, line.name.c_str());
    };

    for (size_t i = 0; i < finishedLines_.size(); ++i) {
        if (static_cast<int>(i) == editingLineIndex_) {
            continue;
        }
        const bool selected = activeTool_ == MapTool::Select && static_cast<int>(i) == selectedLineIndex_;
        drawLabel(finishedLines_[i], selected ? IM_COL32(255, 220, 80, 255) : IM_COL32(120, 220, 255, 255));
    }
    if (draftLine_.points.size() >= 2) {
        SurveyLine preview{0, draftNameBuf_, draftLine_.points};
        drawLabel(preview, IM_COL32(255, 210, 80, 255));
    }
}

void App::render() {
    SDL_SetRenderDrawColor(renderer_, 15, 15, 18, 255);
    SDL_RenderClear(renderer_);

    SDL_Rect sidebarRect{0, 0, kSidebarWidth, windowHeight_};
    SDL_SetRenderDrawColor(renderer_, 28, 28, 31, 255);
    SDL_RenderFillRect(renderer_, &sidebarRect);

    renderMapArea();
    renderUi();
    SDL_RenderPresent(renderer_);
}

void App::run() {
    while (running_) {
        processEvents();
        update();
        render();
    }
}
