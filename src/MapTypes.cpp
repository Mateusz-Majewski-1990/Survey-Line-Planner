#include "MapTypes.h"

const char* mapSourceLabel(MapSource source) {
    switch (source) {
    case MapSource::SatelliteEox: return "Satellite (EOX Sentinel-2)";
    case MapSource::SatelliteEsri: return "Satellite (Esri World)";
    case MapSource::OsmStandard: return "OpenStreetMap";
    case MapSource::EmodnetBathymetry: return "EMODnet bathymetry (slow)";
    case MapSource::NoaaCharts: return "NOAA charts (slow)";
    }
    return "Unknown";
}

const char* mapSourceAttribution(MapSource source) {
    switch (source) {
    case MapSource::SatelliteEox:
        return "Imagery: Sentinel-2 cloudless (EOX / CC-BY-NC-SA 4.0)";
    case MapSource::SatelliteEsri:
        return "Imagery: Esri World Imagery (planning only)";
    case MapSource::OsmStandard:
        return "Map: OpenStreetMap contributors (ODbL)";
    case MapSource::EmodnetBathymetry:
        return "Map: EMODnet Bathymetry (CC-BY) - not for navigation";
    case MapSource::NoaaCharts:
        return "Map: NOAA Chart Display (public domain) - not for navigation";
    }
    return "";
}

bool mapSourceUsesTiles(MapSource source) {
    return source == MapSource::SatelliteEox
        || source == MapSource::SatelliteEsri
        || source == MapSource::OsmStandard;
}

int mapSourceMaxNativeZoom(MapSource source) {
    switch (source) {
    case MapSource::SatelliteEox: return 15;
    case MapSource::SatelliteEsri: return 19;
    case MapSource::OsmStandard: return 19;
    case MapSource::EmodnetBathymetry: return 14;
    case MapSource::NoaaCharts: return 13;
    }
    return 14;
}
