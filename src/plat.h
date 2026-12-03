// plat.h - small platform helpers so the converter core can handle Unicode
// paths on Windows and plain paths everywhere else.
#pragma once

#include <cstdio>
#include <string>

// Opens a file whose path is UTF-8 encoded. Mode is an fopen mode string.
std::FILE* platOpen(const std::string& utf8Path, const char* mode);

#ifdef _WIN32
std::wstring platToWide(const std::string& utf8);
std::string platToUtf8(const std::wstring& wide);
#endif
