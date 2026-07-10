# Survey Line Planner

Desktop application for planning hydrographic survey lines on a map. Draw lines in UTM, create parallel offsets, and export results to CSV or ESRI Shapefile for use in QGIS or other GIS software.

**Current version:** v0.5.0

## Screenshots

### Overview and map settings

Main window with the sidebar (basemap, zoom, UTM zone) and satellite map view.

![Overview and map properties](1_Overview-and-map-properties.jpg)

### Drawing a survey line

Draw mode: click on the map to add vertices, preview segment length, finish or clear the draft line.

![Drawing a survey line](2-Drawing-a-survey-line.jpg)

### Selecting a survey line

Select mode: pick a finished line on the map, rename it, edit vertices, or delete it.

![Selecting a survey line](3-Selecting-a-survey-line.jpg)

### Parallel lines and editing

Create parallel lines at a given offset from an existing line; edit an existing line by continuing to add or move points.

![Parallel lines and editing a survey line](4-Parallel-lines-and-editing-a-survey-line.jpg)

## Features

- **Map sources:** Esri World Imagery, EOX Sentinel-2, OpenStreetMap, EMODnet bathymetry (WMS), NOAA charts (WMS)
- **Drawing:** polylines with point count and length; optional perpendicular snap for the next point
- **Selection:** rename, delete, continue editing a finished line
- **Parallel lines:** offset in metres from any finished line, with undo
- **Coordinates:** UTM (configurable zone, northern/southern hemisphere); live cursor readout
- **Export:** CSV (points per line) and SHP (separate `_lines` and `_points` layers, WGS 84 / UTM)
- **Import:** CSV

## Controls

| Action | Input |
|--------|--------|
| Add point / select line | Left click on map |
| Pan map | Right drag |
| Zoom | Mouse wheel |

## Build (Windows)

Requirements: **CMake**, **MinGW g++** (e.g. WinLibs), internet on first configure (SDL2 and Dear ImGui are fetched automatically).

```bat
build.bat
```

Or manually:

```bat
mkdir build
cd build
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build . --parallel
```

The executable is copied to `SurveyLinePlanner.exe` in the project root.

## Project layout

```
src/           Application source (C++17)
third_party/   stb_image (downloaded by CMake if missing)
build/         CMake build directory (generated)
```

## Stack

- C++17, CMake
- SDL2, Dear ImGui
- XYZ tile maps + optional WMS
- WinHTTP (tile/WMS download)

## Export notes

- **CSV:** `profile_id`, `profile_name`, `point_index`, `easting`, `northing`, `utm_zone`, `hemisphere`
- **SHP:** WGS 84 / UTM (`.prj` matches the zone set in the app). For Polish Geoportal orthophoto in QGIS, use WMTS with tile matrix **EPSG:2180** and reproject on the fly, or set the project coordinate system to match your data.

## Roadmap / TODO

- **Numeric point entry:** add the next vertex on a survey line by typing coordinates (easting/northing), or by length only, or by azimuth only, or by length and azimuth from the previous point.
- **Point editing:** move existing vertices on a finished survey line — e.g. drag-and-drop on the map, or edit a point’s coordinates in the sidebar.
- **Line colors:** choose the display color for survey lines on the map.

## Disclaimer

Map layers are for **planning only**. Satellite imagery, OSM, EMODnet, and NOAA sources are not intended for navigation. Always verify geometry against official survey control.

## License

See [LICENSE](LICENSE) if present; otherwise specify your license before publishing the repository.
