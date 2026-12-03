// plat.cpp
#include "plat.h"

#ifdef _WIN32
#include <windows.h>

std::wstring platToWide(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &w[0], n);
    return w;
}

std::string platToUtf8(const std::wstring& wide) {
    if (wide.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), nullptr, 0, nullptr,
                                nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::FILE* platOpen(const std::string& utf8Path, const char* mode) {
    std::wstring wpath = platToWide(utf8Path);
    std::wstring wmode;
    for (const char* p = mode; *p; ++p) wmode.push_back((wchar_t)*p);
    return _wfopen(wpath.c_str(), wmode.c_str());
}

#else

#include <cstdio>

std::FILE* platOpen(const std::string& path, const char* mode) {
    return std::fopen(path.c_str(), mode);
}

#endif
