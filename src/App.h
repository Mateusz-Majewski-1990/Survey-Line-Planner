#pragma once

#include "Coordinates.h"
#include "MapTypes.h"
#include "SurveyGeometry.h"
#include "TileMapLayer.h"
#include "WmsMapLayer.h"

#include <SDL.h>
#include <mutex>
#include <string>
#include <vector>

enum class MapTool {
    Draw,
    Select
};

class App {
public:
    bool init();
    void shutdown();
    void run();

private:
    void processEvents();
    void update();
    void render();
    void renderMapArea();
    void renderUi();
    void renderLineLabels() const;
    void renderDraftSegmentPreview() const;
    void renderCursorOverlay() const;

    void resetViewForSource();
    void changeMapSource(MapSource source);
    void zoomMap(bool zoomIn);
    void requestMapRefresh();
    void commitPanOffset();
    void onWmsImageReady(const std::vector<unsigned char>& png);
    bool screenToUtm(int sx, int sy, UtmPoint& out) const;
    bool utmToScreen(const UtmPoint& utm, float& sx, float& sy) const;
    void utmToScreenRaw(const UtmPoint& utm, float& sx, float& sy) const;
    bool clipSegmentToMap(float& x0, float& y0, float& x1, float& y1) const;
    void getViewTopLeftWorldPx(double& topLeftPx, double& topLeftPy) const;
    bool openCsvFile(std::string& path);
    bool saveCsvFile(std::string& path);
    bool saveShpFile(std::string& path);
    bool usesTileMap() const;

    void finishDraftLine();
    void startNewDraft();
    const SurveyLine* parallelSourceLine() const;
    void addFinishedLine(SurveyLine line);
    void addParallelLine(SurveyLine line);
    void undoLastParallelLine();
    int hitTestLine(const UtmPoint& utm) const;
    void deleteSelectedLine();
    void applySelectedLineRename();
    void beginEditingSelectedLine();
    double lineHitThresholdMeters() const;

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* wmsTexture_ = nullptr;
    int wmsCaptureZoom_ = 0;
    int wmsRequestedZoom_ = 0;

    TileMapLayer tileMap_;
    WmsMapLayer wms_;
    CoordinateSystem coords_;
    MapViewState view_;
    MapSource mapSource_ = MapSource::SatelliteEsri;

    MapTool activeTool_ = MapTool::Draw;
    std::vector<SurveyLine> finishedLines_;
    SurveyLine draftLine_;
    int nextLineId_ = 1;
    int parallelSourceChoice_ = 0;
    int selectedLineIndex_ = -1;
    int editingLineIndex_ = -1;
    int lastParallelLineId_ = -1;
    char draftNameBuf_[128] = "Line 1";
    char parallelNameBuf_[128] = "";
    char selectedLineNameBuf_[128] = "";
    bool perpendicularMode_ = false;

    bool sectionMapExpanded_ = false;
    bool sectionDrawingExpanded_ = true;
    bool sectionParallelExpanded_ = true;
    bool sectionProjectExpanded_ = true;

    int utmZone_ = 33;
    bool northern_ = true;
    float offsetMeters_ = 100.0f;

    UtmPoint cursorUtm_{};
    bool hasCursorUtm_ = false;

    int windowWidth_ = 1280;
    int windowHeight_ = 800;
    static constexpr int kSidebarWidth = 384;

    bool panning_ = false;
    int panOffsetPxX_ = 0;
    int panOffsetPxY_ = 0;
    Uint32 lastMapInteractionTick_ = 0;
    static constexpr Uint32 kMapRefreshDelayMs = 200;
    static constexpr int kMinTileZoom = 7;
    static constexpr int kMaxTileZoom = 22;
    bool mapDirty_ = true;
    bool running_ = true;
    bool pendingWmsImage_ = false;
    std::vector<unsigned char> pendingWmsPng_;
    std::mutex pendingWmsMutex_;
    std::string statusMessage_;
    std::string mapAttribution_;
};
