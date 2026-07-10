#pragma once

#include "SurveyGeometry.h"

#include <string>
#include <vector>

class ShpIO {
public:
    // Writes <base>_lines.{shp,shx,dbf,prj} and <base>_points.{shp,shx,dbf,prj}.
    // basePath is the path chosen in the save dialog (with or without .shp extension).
    static bool exportLines(const std::vector<SurveyLine>& lines, int zone, bool northern,
        const std::string& basePath, std::string& error);
};
