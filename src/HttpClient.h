#pragma once

#include <string>
#include <vector>

class HttpClient {
public:
    static bool get(const std::wstring& url, std::vector<unsigned char>& outBody, std::string& outError);
};
