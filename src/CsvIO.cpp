#include "CsvIO.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>

namespace {
std::string trim(const std::string& text) {
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return {};
    }
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

std::string stripQuotes(const std::string& text) {
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
        return text.substr(1, text.size() - 2);
    }
    return text;
}

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> parts;
    std::string current;
    bool inQuotes = false;

    for (size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == '"') {
            if (inQuotes && i + 1 < line.size() && line[i + 1] == '"') {
                current.push_back('"');
                ++i;
            } else {
                inQuotes = !inQuotes;
            }
            continue;
        }
        if (ch == ',' && !inQuotes) {
            parts.push_back(trim(current));
            current.clear();
            continue;
        }
        current.push_back(ch);
    }

    parts.push_back(trim(current));
    return parts;
}

bool parseInt(const std::string& text, int& out) {
    try {
        size_t consumed = 0;
        const int value = std::stoi(text, &consumed);
        if (consumed != text.size()) {
            return false;
        }
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseDouble(const std::string& text, double& out) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    stream >> out;
    return !stream.fail() && stream.eof();
}

struct CsvRow {
    int profileId = 0;
    std::string profileName;
    int pointIndex = 0;
    double easting = 0.0;
    double northing = 0.0;
    int zone = 0;
    bool northern = true;
};
}

bool CsvIO::exportLines(const std::vector<SurveyLine>& lines, int zone, bool northern,
    const std::string& path, std::string& error) {
    std::ofstream file(path);
    if (!file) {
        error = "Cannot open file for writing: " + path;
        return false;
    }

    file.imbue(std::locale::classic());
    file << std::fixed << std::setprecision(3);

    file << "profile_id,profile_name,point_index,easting,northing,utm_zone,hemisphere\n";
    for (const auto& line : lines) {
        for (size_t i = 0; i < line.points.size(); ++i) {
            file << line.id << ","
                 << '"' << line.name << '"' << ","
                 << i << ","
                 << line.points[i].easting << ","
                 << line.points[i].northing << ","
                 << zone << ","
                 << (northern ? "N" : "S") << "\n";
        }
    }
    return true;
}

bool CsvIO::importLines(std::vector<SurveyLine>& lines, int& zone, bool& northern,
    const std::string& path, std::string& error) {
    std::ifstream file(path);
    if (!file) {
        error = "Cannot open file for reading: " + path;
        return false;
    }

    std::string header;
    if (!std::getline(file, header)) {
        error = "Empty CSV file";
        return false;
    }

    std::vector<CsvRow> rows;
    std::string row;
    while (std::getline(file, row)) {
        if (trim(row).empty()) {
            continue;
        }

        const auto cols = splitCsvLine(row);
        if (cols.size() < 6) {
            continue;
        }

        CsvRow parsed;
        if (!parseInt(cols[0], parsed.profileId)) {
            continue;
        }
        parsed.profileName = stripQuotes(cols[1]);
        if (cols.size() >= 3 && !cols[2].empty()) {
            if (!parseInt(cols[2], parsed.pointIndex)) {
                continue;
            }
        }
        if (!parseDouble(cols[3], parsed.easting) || !parseDouble(cols[4], parsed.northing)) {
            continue;
        }
        if (!parseInt(cols[5], parsed.zone)) {
            continue;
        }
        parsed.northern = true;
        if (cols.size() >= 7) {
            const std::string hem = cols[6];
            parsed.northern = (hem == "N" || hem == "n");
        }

        rows.push_back(parsed);
    }

    if (rows.empty()) {
        error = "No survey lines found in CSV";
        return false;
    }

    std::map<int, std::vector<CsvRow>> grouped;
    for (const auto& parsed : rows) {
        grouped[parsed.profileId].push_back(parsed);
    }

    lines.clear();
    lines.reserve(grouped.size());

    for (auto& [profileId, profileRows] : grouped) {
        std::sort(profileRows.begin(), profileRows.end(),
            [](const CsvRow& a, const CsvRow& b) {
                return a.pointIndex < b.pointIndex;
            });

        SurveyLine line;
        line.id = profileId;
        line.name = profileRows.front().profileName;
        line.points.reserve(profileRows.size());

        for (const auto& pointRow : profileRows) {
            line.points.push_back({pointRow.easting, pointRow.northing});
            zone = pointRow.zone;
            northern = pointRow.northern;
        }

        lines.push_back(std::move(line));
    }

    std::sort(lines.begin(), lines.end(),
        [](const SurveyLine& a, const SurveyLine& b) {
            return a.id < b.id;
        });

    return true;
}
