// ui.h - native Win32 front end for the DXF -> GDSII converter.
#pragma once

#include <windows.h>

#include <string>

namespace ui {
// Opens the window; when initialPath is not empty that drawing is loaded first.
int run(HINSTANCE inst, int showCmd, const std::wstring& initialPath);
}
