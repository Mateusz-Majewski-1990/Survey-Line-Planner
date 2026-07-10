#pragma once

enum class MapSource {
    SatelliteEox,      // Sentinel-2 cloudless (Europe, free)
    SatelliteEsri,     // Esri World Imagery
    OsmStandard,       // OpenStreetMap
    EmodnetBathymetry, // slow WMS
    NoaaCharts         // slow WMS
};

struct MapViewState {
    double centerLat = 54.52;
    double centerLon = 18.54;
    int tileZoom = 12;
};

const char* mapSourceLabel(MapSource source);
const char* mapSourceAttribution(MapSource source);
bool mapSourceUsesTiles(MapSource source);
int mapSourceMaxNativeZoom(MapSource source);
