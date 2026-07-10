#include "HttpClient.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <array>
#include <sstream>

namespace {
std::wstring queryHeader(HINTERNET request, DWORD infoLevel) {
    DWORD size = 0;
    WinHttpQueryHeaders(request, infoLevel, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_OUTPUT_BUFFER,
        &size, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size == 0) {
        return {};
    }
    std::wstring value(size / sizeof(wchar_t), L'\0');
    if (!WinHttpQueryHeaders(request, infoLevel, WINHTTP_HEADER_NAME_BY_INDEX, value.data(),
            &size, WINHTTP_NO_HEADER_INDEX)) {
        return {};
    }
    if (!value.empty() && value.back() == L'\0') {
        value.pop_back();
    }
    return value;
}
}

bool HttpClient::get(const std::wstring& url, std::vector<unsigned char>& outBody, std::string& outError) {
    outBody.clear();
    outError.clear();

    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    wchar_t extra[2048]{};
    parts.lpszHostName = host;
    parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    parts.lpszExtraInfo = extra;
    parts.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));

    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) {
        outError = "WinHttpCrackUrl failed";
        return false;
    }

    const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    HINTERNET session = WinHttpOpen(L"SurveyLinePlanner/0.5",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        outError = "WinHttpOpen failed";
        return false;
    }

    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));

    HINTERNET connect = WinHttpConnect(session, parts.lpszHostName, parts.nPort, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        outError = "WinHttpConnect failed";
        return false;
    }

    std::wstring requestPath = parts.lpszUrlPath;
    if (extra[0] != L'\0') {
        requestPath += parts.lpszExtraInfo;
    }

    const DWORD flags = secure ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", requestPath.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        outError = "WinHttpOpenRequest failed";
        return false;
    }

    DWORD securityFlags = SECURITY_FLAG_IGNORE_UNKNOWN_CA
        | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE
        | SECURITY_FLAG_IGNORE_CERT_CN_INVALID
        | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID;
    WinHttpSetOption(request, WINHTTP_OPTION_SECURITY_FLAGS, &securityFlags, sizeof(securityFlags));

    const wchar_t* headers = L"Accept: image/png, */*\r\nAccept-Encoding: identity\r\n";
    BOOL ok = WinHttpSendRequest(request, headers, static_cast<DWORD>(-1),
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!ok || !WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        outError = "HTTP request failed";
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
    if (statusCode != 200) {
        std::ostringstream oss;
        oss << "HTTP status " << statusCode;
        outError = oss.str();
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return false;
    }

    while (true) {
        DWORD read = 0;
        std::array<unsigned char, 16384> chunk{};
        if (!WinHttpReadData(request, chunk.data(), static_cast<DWORD>(chunk.size()), &read)) {
            outError = "WinHttpReadData failed";
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            return false;
        }
        if (read == 0) {
            break;
        }
        outBody.insert(outBody.end(), chunk.begin(), chunk.begin() + read);
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);

    if (outBody.empty()) {
        outError = "Empty HTTP response";
        return false;
    }

    if (outBody.size() < 3) {
        outError = "Response too small";
        return false;
    }

    const bool isPng = outBody.size() >= 4 && outBody[0] == 0x89 && outBody[1] == 'P' && outBody[2] == 'N' && outBody[3] == 'G';
    const bool isJpeg = outBody[0] == 0xFF && outBody[1] == 0xD8 && outBody[2] == 0xFF;
    if (!isPng && !isJpeg) {
        outError = "Response is not an image (PNG/JPEG)";
        if (outBody[0] == '<') {
            outError += " (server XML/HTML error)";
        }
        return false;
    }

    return true;
}
