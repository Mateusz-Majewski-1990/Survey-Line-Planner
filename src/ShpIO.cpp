#include "ShpIO.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace {
constexpr int32_t kShapePoint = 1;
constexpr int32_t kShapePolyLine = 3;

void appendLe16(std::vector<uint8_t>& buf, uint16_t value) {
    buf.push_back(static_cast<uint8_t>(value & 0xff));
    buf.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
}

void appendLe32(std::vector<uint8_t>& buf, int32_t value) {
    buf.push_back(static_cast<uint8_t>(value & 0xff));
    buf.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
    buf.push_back(static_cast<uint8_t>((value >> 16) & 0xff));
    buf.push_back(static_cast<uint8_t>((value >> 24) & 0xff));
}

void appendBe32(std::vector<uint8_t>& buf, int32_t value) {
    buf.push_back(static_cast<uint8_t>((value >> 24) & 0xff));
    buf.push_back(static_cast<uint8_t>((value >> 16) & 0xff));
    buf.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
    buf.push_back(static_cast<uint8_t>(value & 0xff));
}

void appendLe64(std::vector<uint8_t>& buf, double value) {
    uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<uint8_t>((bits >> (8 * i)) & 0xff));
    }
}

std::string stripExtension(const std::string& path) {
    const auto slash = path.find_last_of("/\\");
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
        return path;
    }
    return path.substr(0, dot);
}

std::string utmPrjWkt(int zone, bool northern) {
    const double centralMeridian = zone * 6.0 - 183.0;
    const double falseNorthing = northern ? 0.0 : 10000000.0;
    std::ostringstream wkt;
    wkt.setf(std::ios::fixed);
    wkt.precision(1);
    wkt << "PROJCS[\"WGS_1984_UTM_Zone_" << zone << (northern ? "N" : "S") << "\","
        << "GEOGCS[\"GCS_WGS_1984\",DATUM[\"D_WGS_1984\","
        << "SPHEROID[\"WGS_1984\",6378137.0,298.257223563]],"
        << "PRIMEM[\"Greenwich\",0.0],UNIT[\"Degree\",0.0174532925199433]],"
        << "PROJECTION[\"Transverse_Mercator\"],"
        << "PARAMETER[\"False_Easting\",500000.0],"
        << "PARAMETER[\"False_Northing\"," << falseNorthing << "],"
        << "PARAMETER[\"Central_Meridian\"," << centralMeridian << "],"
        << "PARAMETER[\"Scale_Factor\",0.9996],"
        << "PARAMETER[\"Latitude_Of_Origin\",0.0],"
        << "UNIT[\"Meter\",1.0]]";
    return wkt.str();
}

struct Bounds {
    double xmin = 0.0;
    double ymin = 0.0;
    double xmax = 0.0;
    double ymax = 0.0;
    bool valid = false;

    void include(double x, double y) {
        if (!valid) {
            xmin = xmax = x;
            ymin = ymax = y;
            valid = true;
            return;
        }
        xmin = std::min(xmin, x);
        ymin = std::min(ymin, y);
        xmax = std::max(xmax, x);
        ymax = std::max(ymax, y);
    }
};

struct DbfField {
    char name[11]{};
    char type = 'C';
    uint8_t length = 0;
    uint8_t decimals = 0;
};

struct DbfTable {
    std::vector<DbfField> fields;
    std::vector<std::vector<std::string>> rows;
};

void setFieldName(DbfField& field, const char* name) {
    std::memset(field.name, ' ', 11);
    const size_t len = std::min(std::strlen(name), size_t{10});
    std::memcpy(field.name, name, len);
}

bool writeBinaryFile(const std::string& path, const std::vector<uint8_t>& data, std::string& error) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        error = "Cannot write file: " + path;
        return false;
    }
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!file) {
        error = "Write failed: " + path;
        return false;
    }
    return true;
}

bool writeTextFile(const std::string& path, const std::string& text, std::string& error) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        error = "Cannot write file: " + path;
        return false;
    }
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file) {
        error = "Write failed: " + path;
        return false;
    }
    return true;
}

std::string padField(const std::string& value, uint8_t width) {
    if (value.size() >= width) {
        return value.substr(0, width);
    }
    return value + std::string(width - value.size(), ' ');
}

bool writeDbf(const std::string& path, const DbfTable& table, std::string& error) {
    if (table.fields.empty()) {
        error = "DBF has no fields";
        return false;
    }

    uint16_t recordLength = 1;
    for (const auto& field : table.fields) {
        recordLength = static_cast<uint16_t>(recordLength + field.length);
    }

    const uint16_t headerLength = static_cast<uint16_t>(32 + table.fields.size() * 32 + 1);
    std::vector<uint8_t> data;
    data.reserve(headerLength + table.rows.size() * recordLength + 1);

    data.push_back(0x03);
    data.push_back(125);
    data.push_back(1);
    data.push_back(1);
    appendLe32(data, static_cast<int32_t>(table.rows.size()));
    appendLe16(data, headerLength);
    appendLe16(data, recordLength);
    for (int i = 0; i < 20; ++i) {
        data.push_back(0);
    }

    for (const auto& field : table.fields) {
        data.insert(data.end(), field.name, field.name + 11);
        data.push_back(field.type);
        for (int i = 0; i < 4; ++i) {
            data.push_back(0);
        }
        data.push_back(field.length);
        data.push_back(field.decimals);
        for (int i = 0; i < 14; ++i) {
            data.push_back(0);
        }
    }
    data.push_back(0x0D);

    for (const auto& row : table.rows) {
        data.push_back(0x20);
        for (size_t i = 0; i < table.fields.size(); ++i) {
            const std::string cell = padField(row[i], table.fields[i].length);
            data.insert(data.end(), cell.begin(), cell.end());
        }
    }
    data.push_back(0x1A);

    return writeBinaryFile(path, data, error);
}

struct ShapeRecord {
    std::vector<uint8_t> content;
    Bounds bounds;
};

ShapeRecord makePointRecord(double x, double y) {
    ShapeRecord record;
    appendLe32(record.content, kShapePoint);
    appendLe64(record.content, x);
    appendLe64(record.content, y);
    record.bounds.include(x, y);
    return record;
}

ShapeRecord makePolyLineRecord(const std::vector<UtmPoint>& points) {
    ShapeRecord record;
    Bounds bounds;
    for (const auto& point : points) {
        bounds.include(point.easting, point.northing);
    }

    appendLe32(record.content, kShapePolyLine);
    appendLe64(record.content, bounds.xmin);
    appendLe64(record.content, bounds.ymin);
    appendLe64(record.content, bounds.xmax);
    appendLe64(record.content, bounds.ymax);
    appendLe32(record.content, 1);
    appendLe32(record.content, static_cast<int32_t>(points.size()));
    appendLe32(record.content, 0);
    for (const auto& point : points) {
        appendLe64(record.content, point.easting);
        appendLe64(record.content, point.northing);
    }

    record.bounds = bounds;
    return record;
}

bool writeShapefileSet(const std::string& pathWithoutExt, int32_t shapeType,
    const std::vector<ShapeRecord>& records, const DbfTable& dbf, const std::string& prj,
    std::string& error) {
    if (records.size() != dbf.rows.size()) {
        error = "Shape/DBF row count mismatch";
        return false;
    }

    std::vector<uint8_t> shpBody;
    std::vector<uint8_t> shxBody;
    Bounds fileBounds;
    int32_t shpOffsetWords = 50;

    for (size_t i = 0; i < records.size(); ++i) {
        const int32_t contentBytes = static_cast<int32_t>(records[i].content.size());
        const int32_t paddedBytes = contentBytes + (contentBytes % 2);
        const int32_t contentWords = paddedBytes / 2;

        appendBe32(shxBody, shpOffsetWords);
        appendBe32(shxBody, contentWords);

        appendBe32(shpBody, static_cast<int32_t>(i + 1));
        appendBe32(shpBody, contentWords);
        shpBody.insert(shpBody.end(), records[i].content.begin(), records[i].content.end());
        if (contentBytes % 2 != 0) {
            shpBody.push_back(0);
        }

        if (records[i].bounds.valid) {
            if (!fileBounds.valid) {
                fileBounds = records[i].bounds;
            } else {
                fileBounds.include(records[i].bounds.xmin, records[i].bounds.ymin);
                fileBounds.include(records[i].bounds.xmax, records[i].bounds.ymax);
            }
        }

        shpOffsetWords += 4 + contentWords;
    }

    std::vector<uint8_t> shp;
    std::vector<uint8_t> shx;
    shp.reserve(100 + shpBody.size());
    shx.reserve(100 + shxBody.size());

    appendBe32(shp, 9994);
    for (int i = 0; i < 5; ++i) {
        appendBe32(shp, 0);
    }
    const int32_t shpFileWords = static_cast<int32_t>((100 + shpBody.size()) / 2);
    appendBe32(shp, shpFileWords);
    appendLe32(shp, 1000);
    appendLe32(shp, shapeType);
    if (fileBounds.valid) {
        appendLe64(shp, fileBounds.xmin);
        appendLe64(shp, fileBounds.ymin);
        appendLe64(shp, fileBounds.xmax);
        appendLe64(shp, fileBounds.ymax);
    } else {
        for (int i = 0; i < 4; ++i) {
            appendLe64(shp, 0.0);
        }
    }
    for (int i = 0; i < 4; ++i) {
        appendLe64(shp, 0.0);
    }
    shp.insert(shp.end(), shpBody.begin(), shpBody.end());

    appendBe32(shx, 9994);
    for (int i = 0; i < 5; ++i) {
        appendBe32(shx, 0);
    }
    const int32_t shxFileWords = static_cast<int32_t>((100 + shxBody.size()) / 2);
    appendBe32(shx, shxFileWords);
    appendLe32(shx, 1000);
    appendLe32(shx, shapeType);
    if (fileBounds.valid) {
        appendLe64(shx, fileBounds.xmin);
        appendLe64(shx, fileBounds.ymin);
        appendLe64(shx, fileBounds.xmax);
        appendLe64(shx, fileBounds.ymax);
    } else {
        for (int i = 0; i < 4; ++i) {
            appendLe64(shx, 0.0);
        }
    }
    for (int i = 0; i < 4; ++i) {
        appendLe64(shx, 0.0);
    }
    shx.insert(shx.end(), shxBody.begin(), shxBody.end());

    const std::string shpPath = pathWithoutExt + ".shp";
    const std::string shxPath = pathWithoutExt + ".shx";
    const std::string dbfPath = pathWithoutExt + ".dbf";
    const std::string prjPath = pathWithoutExt + ".prj";

    if (!writeBinaryFile(shpPath, shp, error)) {
        return false;
    }
    if (!writeBinaryFile(shxPath, shx, error)) {
        return false;
    }
    if (!writeDbf(dbfPath, dbf, error)) {
        return false;
    }
    if (!writeTextFile(prjPath, prj, error)) {
        return false;
    }
    return true;
}
}

bool ShpIO::exportLines(const std::vector<SurveyLine>& lines, int zone, bool northern,
    const std::string& basePath, std::string& error) {
    if (lines.empty()) {
        error = "No survey lines to export";
        return false;
    }

    const std::string base = stripExtension(basePath);
    const std::string prj = utmPrjWkt(zone, northern);

    std::vector<ShapeRecord> lineRecords;
    DbfTable lineDbf;
    DbfField idField{};
    DbfField nameField{};
    setFieldName(idField, "PROF_ID");
    idField.type = 'N';
    idField.length = 10;
    idField.decimals = 0;
    setFieldName(nameField, "NAME");
    nameField.type = 'C';
    nameField.length = 64;
    lineDbf.fields = {idField, nameField};

    std::vector<ShapeRecord> pointRecords;
    DbfTable pointDbf;
    DbfField pointIdField = idField;
    DbfField pointNameField = nameField;
    DbfField pointIdxField{};
    setFieldName(pointIdxField, "PT_IDX");
    pointIdxField.type = 'N';
    pointIdxField.length = 6;
    pointIdxField.decimals = 0;
    pointDbf.fields = {pointIdField, pointNameField, pointIdxField};

    for (const auto& line : lines) {
        if (line.points.size() >= 2) {
            lineRecords.push_back(makePolyLineRecord(line.points));
            lineDbf.rows.push_back({
                std::to_string(line.id),
                line.name
            });
        }

        for (size_t i = 0; i < line.points.size(); ++i) {
            pointRecords.push_back(makePointRecord(line.points[i].easting, line.points[i].northing));
            pointDbf.rows.push_back({
                std::to_string(line.id),
                line.name,
                std::to_string(i)
            });
        }
    }

    if (lineRecords.empty() && pointRecords.empty()) {
        error = "No geometry to export";
        return false;
    }

    if (!lineRecords.empty()) {
        if (!writeShapefileSet(base + "_lines", kShapePolyLine, lineRecords, lineDbf, prj, error)) {
            return false;
        }
    }

    if (!pointRecords.empty()) {
        if (!writeShapefileSet(base + "_points", kShapePoint, pointRecords, pointDbf, prj, error)) {
            return false;
        }
    }

    return true;
}
