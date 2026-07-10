#pragma once

#include "SurveyGeometry.h"

#include <string>
#include <vector>

class CsvIO {
public:
    static bool exportLines(const std::vector<SurveyLine>& lines, int zone, bool northern,
        const std::string& path, std::string& error);
    static bool importLines(std::vector<SurveyLine>& lines, int& zone, bool& northern,
        const std::string& path, std::string& error);
};
