// main.cpp - entry point. Starts the GUI; also supports a headless batch mode
// (dxf2gds.exe --batch in.dxf [out.gds]) which is used by the test harness.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "convert.h"
#include "dxf.h"
#include "plat.h"
#include "ui.h"

namespace {

std::string replaceExtUtf8(const std::string& path, const char* ext) {
    size_t p = path.find_last_of("/\\");
    std::string dir = p == std::string::npos ? std::string() : path.substr(0, p + 1);
    std::string base = p == std::string::npos ? path : path.substr(p + 1);
    size_t d = base.find_last_of('.');
    if (d != std::string::npos) base = base.substr(0, d);
    return dir + base + ext;
}

int batchConvert(const std::wstring& inW, const std::wstring& outW) {
    std::string in = platToUtf8(inW);
    std::string out = outW.empty() ? replaceExtUtf8(in, ".gds") : platToUtf8(outW);

    dxf::Doc doc;
    std::string err;
    if (!doc.load(in, &err)) {
        std::string msg = "load error: " + err + "\n";
        std::FILE* f = platOpen(out + ".log", "wb");
        if (f) {
            std::fwrite(msg.data(), 1, msg.size(), f);
            std::fclose(f);
        }
        return 3;
    }
    conv::Options o;
    conv::Result r;
    bool ok = conv::convert(doc, o, out, r);

    std::string text;
    text += "in  : " + in + "\n";
    text += "out : " + out + "\n";
    text += r.unitText + "\n";
    if (ok) {
        char b[512];
        std::snprintf(b, sizeof(b),
                      "OK boundaries=%d paths=%d texts=%d refs=%d baked=%d skipped=%d "
                      "unsupported=%d cells=%d bbox=%.3f %.3f %.3f %.3f\n",
                      r.stats.boundaries, r.stats.paths, r.stats.texts, r.stats.refs,
                      r.stats.bakedRefs, r.stats.skipped, r.stats.unsupported, r.cells, r.minX,
                      r.minY, r.maxX, r.maxY);
        text += b;
    } else {
        text += "convert error: " + r.error + "\n";
    }
    for (const std::string& l : r.log) text += "log: " + l + "\n";

    std::FILE* f = platOpen(out + ".log", "wb");
    if (f) {
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
    }
    return ok ? 0 : 4;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int showCmd) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring initial;
    int rc = -1;

    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"--batch") == 0 && i + 1 < argc) {
                std::wstring in = argv[i + 1];
                std::wstring out;
                if (i + 2 < argc && argv[i + 2][0] != L'-') out = argv[i + 2];
                rc = batchConvert(in, out);
                break;
            }
            if (argv[i][0] != L'-' && initial.empty()) initial = argv[i];
        }
        LocalFree(argv);
    }
    if (rc >= 0) return rc;
    return ui::run(inst, showCmd, initial);
}
