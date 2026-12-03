// ui.cpp - native Win32 front end. Everything is custom drawn: no common
// controls, no themes, no runtime dependencies.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include "ui.h"

#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cstdio>
#include <string>
#include <vector>

#include "convert.h"
#include "dxf.h"
#include "plat.h"

namespace ui {
namespace {

// ---------------------------------------------------------------------------
// palette: graphite + amber, thin rules, monospaced figures
// ---------------------------------------------------------------------------
const COLORREF C_BG = RGB(15, 18, 20);
const COLORREF C_VIEW = RGB(11, 14, 16);
const COLORREF C_HEADER = RGB(12, 15, 17);
const COLORREF C_PANE = RGB(22, 26, 29);
const COLORREF C_PANE2 = RGB(18, 22, 25);
const COLORREF C_ROW = RGB(26, 31, 34);
const COLORREF C_SEL = RGB(38, 50, 52);
const COLORREF C_EDGE = RGB(40, 47, 50);
const COLORREF C_EDGE2 = RGB(31, 37, 40);
const COLORREF C_TXT = RGB(205, 214, 218);
const COLORREF C_DIM = RGB(120, 133, 138);
const COLORREF C_FAINT = RGB(74, 84, 88);
const COLORREF C_ACCENT = RGB(231, 163, 62);
const COLORREF C_ACCENT_D = RGB(120, 84, 32);
const COLORREF C_ACCENT_L = RGB(246, 190, 106);
const COLORREF C_TEAL = RGB(79, 179, 169);
const COLORREF C_RED = RGB(205, 92, 62);
const COLORREF C_GREEN = RGB(118, 172, 112);
const COLORREF C_GRID = RGB(22, 27, 30);
const COLORREF C_GRID2 = RGB(31, 38, 42);

const wchar_t kClass[] = L"Dxf2GdsFrame";
const wchar_t kTitle[] = L"DXF \x2192 GDS II   \x00B7   版图转换器";

struct R {
    int x = 0, y = 0, w = 0, h = 0;
    int r() const { return x + w; }
    int b() const { return y + h; }
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
    bool hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

enum StepId { ST_DB, ST_WIDTH, ST_TOL, ST_UNITS, ST_LAYER, ST_DT, ST_COUNT };

const double kDbUnits[] = {0.001, 0.002, 0.005, 0.010};
const double kWidths[] = {0.05, 0.10, 0.20, 0.50, 1.00, 2.00};
const double kTols[] = {0.01, 0.02, 0.05, 0.10, 0.25, 0.50};

int indexOf(const double* arr, int n, double v, double eps) {
    int best = 0;
    double bd = 1e300;
    for (int i = 0; i < n; ++i) {
        double d = std::fabs(arr[i] - v);
        if (d < bd) {
            bd = d;
            best = i;
        }
        if (d <= eps) return i;
    }
    return best;
}

std::vector<const wchar_t*> fontFamilies() {
    return {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Noto Sans CJK SC", L"Source Han Sans SC",
            L"SimHei", L"Segoe UI", L"Tahoma"};
}

bool fontExists(const wchar_t* name) {
    HDC dc = GetDC(nullptr);
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, name, LF_FACESIZE - 1);
    bool found = false;
    EnumFontFamiliesExW(
        dc, &lf,
        [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM p) -> int {
            *(bool*)p = true;
            return 0;
        },
        (LPARAM)&found, 0);
    ReleaseDC(nullptr, dc);
    return found;
}

HFONT mkFont(int px, int weight, const wchar_t* face) {
    return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

std::wstring toW(const std::string& u8) {
#ifdef _WIN32
    return platToWide(u8);
#else
    (void)u8;
    return std::wstring();
#endif
}

std::wstring baseName(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    return toW(p == std::string::npos ? path : path.substr(p + 1));
}

std::wstring parentPath(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    return toW(p == std::string::npos ? std::string() : path.substr(0, p));
}

std::string stemOf(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    std::string base = p == std::string::npos ? path : path.substr(p + 1);
    size_t d = base.find_last_of('.');
    return d == std::string::npos ? base : base.substr(0, d);
}

std::string replaceExt(const std::string& path, const char* ext) {
    size_t p = path.find_last_of("/\\");
    std::string dir = p == std::string::npos ? std::string() : path.substr(0, p + 1);
    return dir + stemOf(path) + ext;
}

std::wstring fmt(const wchar_t* f, ...) {
    wchar_t buf[512];
    va_list ap;
    va_start(ap, f);
    _vsnwprintf(buf, 511, f, ap);
    va_end(ap);
    buf[511] = 0;
    return std::wstring(buf);
}

// ---------------------------------------------------------------------------
class Win {
public:
    int create(HINSTANCE inst, int showCmd, const std::wstring& initialPath);

private:
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);
    LRESULT handle(UINT m, WPARAM w, LPARAM l);

    int S(int v) const { return (int)std::lround((double)v * s_); }
    double U(int px) const { return (double)px / s_; }

    void createGdi();
    void destroyGdi();
    void layout();
    void invalidate() { InvalidateRect(hwnd_, nullptr, FALSE); }

    void paint(HDC dc, const R& client);
    void drawHeader(HDC dc);
    void drawPanel(HDC dc);
    void drawSection(HDC dc, int y, const wchar_t* num, const wchar_t* zh, const wchar_t* en);
    void drawSource(HDC dc);
    void drawButton(HDC dc, const R& r, const std::wstring& label, const std::wstring& sub,
                    bool primary, bool enabled);
    R minusBox(int id) const;
    R plusBox(int id) const;
    R valueBox(int id) const;
    void drawStepper(HDC dc, int id, const std::wstring& label, const std::wstring& value,
                     bool enabled);
    void drawToggle(HDC dc, const R& r, const std::wstring& label, bool on);
    void drawLayerList(HDC dc);
    void drawCanvas(HDC dc);
    void drawDropZone(HDC dc);
    void drawLog(HDC dc);
    void drawStatus(HDC dc);
    void drawGrid(HDC dc, const R& view);
    void drawShapes(HDC dc, const R& view);
    void drawScaleBar(HDC dc, const R& view);

    void txt(HDC dc, const R& r, const std::wstring& s, HFONT f, COLORREF c,
             UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    void right(HDC dc, const R& r, const std::wstring& s, HFONT f, COLORREF c);
    void center(HDC dc, const R& r, const std::wstring& s, HFONT f, COLORREF c);
    static void fill(HDC dc, const R& r, COLORREF c);
    static void rule(HDC dc, int x0, int x1, int y, COLORREF c);
    static void vrule(HDC dc, int x, int y0, int y1, COLORREF c);
    static void box(HDC dc, const R& r, COLORREF c);

    // actions
    void openDialog();
    void saveAsDialog();
    void revealOutput();
    void loadFile(const std::wstring& widePath);
    void runConvert(bool write);
    void refreshLayersFromResult();
    void adjust(int id, int dir);
    void fitView();
    void setStatus(const std::wstring& s, COLORREF c);
    int hoverKey(int x, int y) const;

    int px(double wx) const { return (int)std::lround((double)rView_.cx() + (wx - viewX_) * zoom_); }
    int py(double wy) const { return (int)std::lround((double)rView_.cy() - (wy - viewY_) * zoom_); }

    HINSTANCE inst_ = nullptr;
    HWND hwnd_ = nullptr;
    double s_ = 1.0;

    HFONT fTitle_ = nullptr, fH1_ = nullptr, fBody_ = nullptr, fBodyB_ = nullptr;
    HFONT fSmall_ = nullptr, fSmallB_ = nullptr, fTiny_ = nullptr, fMono_ = nullptr;
    HFONT fBtn_ = nullptr, fBig_ = nullptr;
    std::wstring faceCjk_, faceMono_;

    HPEN penEdge_ = nullptr;
    HBRUSH brBg_ = nullptr;

    // document + options
    dxf::Doc doc_;
    bool hasDoc_ = false;
    std::string inPath_, outPath_;
    conv::Options opt_;
    conv::Result res_;
    std::vector<conv::LayerMapping> layers_;
    int selLayer_ = -1;
    int layerScroll_ = 0;
    std::vector<std::string> log_;
    std::wstring status_ = L"就绪 · READY";
    COLORREF statusColor_ = C_TEAL;
    bool everConverted_ = false;

    // view
    double viewX_ = 0, viewY_ = 0, zoom_ = 1.0;
    bool needFit_ = true;
    bool panning_ = false;
    POINT dragFrom_{0, 0};
    double dragViewX_ = 0, dragViewY_ = 0;

    int cursorX_ = -1, cursorY_ = -1;
    int pressedStep_ = -1, pressedSign_ = 0;
    bool repeating_ = false;
    int hover_ = -1;

    // geometry
    R rHeader_, rPanel_, rCanvas_, rStrip_, rView_, rLog_, rStatus_, rLogTitle_;
    R rSrc_, rPick_, rConvert_, rSaveAs_, rReveal_, rFit_, rTgl_, rList_, rOutLine_;
    R rSteps_[ST_COUNT];
    R rSec_[3];
};

// ---------------------------------------------------------------------------
void Win::createGdi() {
    s_ = (double)GetDeviceCaps(GetDC(nullptr), LOGPIXELSX) / 96.0;
    if (s_ < 1.0) s_ = 1.0;

    faceCjk_ = L"Segoe UI";
    for (const wchar_t* f : fontFamilies()) {
        if (fontExists(f)) {
            faceCjk_ = f;
            break;
        }
    }
    faceMono_ = L"Consolas";
    if (!fontExists(L"Consolas")) faceMono_ = L"Courier New";

    fTitle_ = mkFont(S(23), FW_SEMIBOLD, faceCjk_.c_str());
    fH1_ = mkFont(S(14), FW_SEMIBOLD, faceCjk_.c_str());
    fBody_ = mkFont(S(13), FW_NORMAL, faceCjk_.c_str());
    fBodyB_ = mkFont(S(13), FW_SEMIBOLD, faceCjk_.c_str());
    fSmall_ = mkFont(S(11), FW_NORMAL, faceCjk_.c_str());
    fSmallB_ = mkFont(S(11), FW_SEMIBOLD, faceCjk_.c_str());
    fTiny_ = mkFont(S(10), FW_NORMAL, faceCjk_.c_str());
    fMono_ = mkFont(S(11), FW_NORMAL, faceMono_.c_str());
    fBtn_ = mkFont(S(13), FW_SEMIBOLD, faceCjk_.c_str());
    fBig_ = mkFont(S(14), FW_SEMIBOLD, faceCjk_.c_str());

    penEdge_ = CreatePen(PS_SOLID, 1, C_EDGE);
    brBg_ = CreateSolidBrush(C_BG);
}

void Win::destroyGdi() {
    HFONT f[] = {fTitle_, fH1_, fBody_, fBodyB_, fSmall_, fSmallB_, fTiny_, fMono_, fBtn_, fBig_};
    for (HFONT h : f) {
        if (h) DeleteObject(h);
    }
    if (penEdge_) DeleteObject(penEdge_);
    if (brBg_) DeleteObject(brBg_);
}

void Win::layout() {
    RECT rc = {0, 0, 0, 0};
    GetClientRect(hwnd_, &rc);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;
    const int hdr = S(66);
    const int status = S(26);
    const int logh = S(72);
    const int panelW = std::max(S(330), std::min(S(370), W / 3));

    rHeader_ = {0, 0, W, hdr};
    rStatus_ = {0, H - status, W, status};
    rLog_ = {0, H - status - logh, W, logh};
    rPanel_ = {0, hdr, panelW, H - hdr - status - logh};
    rCanvas_ = {panelW, hdr, W - panelW, H - hdr - status - logh};
    rLogTitle_ = {0, rLog_.y, S(104), logh};

    rStrip_ = {rCanvas_.x, rCanvas_.y, rCanvas_.w, S(34)};
    rView_ = {rCanvas_.x + 1, rCanvas_.y + S(34), rCanvas_.w - 1, rCanvas_.h - S(34)};
    rFit_ = {rStrip_.r() - S(92), rStrip_.y + S(6), S(80), S(22)};

    int x = S(18);
    int w = rPanel_.w - S(36);
    int y = rPanel_.y + S(14);

    rSec_[0] = {x, y, w, S(24)};
    y += S(26);
    rSrc_ = {x, y, w, S(58)};
    y += S(58) + S(8);
    rPick_ = {x, y, w, S(34)};
    y += S(34) + S(14);

    rSec_[1] = {x, y, w, S(24)};
    y += S(26);
    for (int i = 0; i < 4; ++i) {
        rSteps_[i] = {x, y, w, S(28)};
        y += S(31);
    }
    y += S(2);
    rTgl_ = {x, y, w, S(24)};
    y += S(24) + S(14);

    rSec_[2] = {x, y, w, S(24)};
    y += S(26);

    int footerH = S(28) + S(31) + S(40) + S(8) + S(24) + S(6);
    int footerY = rPanel_.b() - footerH;
    rList_ = {x, y, w, std::max(S(48), footerY - y - S(10))};

    int fy = footerY;
    rSteps_[ST_LAYER] = {x, fy, w, S(28)};
    fy += S(31);
    rSteps_[ST_DT] = {x, fy, w, S(28)};
    fy += S(31);
    rConvert_ = {x, fy, w, S(40)};
    fy += S(40) + S(8);
    rOutLine_ = {x, fy, w, S(24)};
    rSaveAs_ = {x + w - S(150), fy + S(1), S(72), S(22)};
    rReveal_ = {x + w - S(72), fy + S(1), S(72), S(22)};
}

R Win::minusBox(int id) const {
    const R& r = rSteps_[id];
    R plus = {r.r() - S(22), r.y + S(3), S(20), r.h - S(6)};
    R val = {plus.x - S(78), plus.y, S(74), plus.h};
    return {val.x - S(22), val.y, S(20), val.h};
}

R Win::plusBox(int id) const {
    const R& r = rSteps_[id];
    return {r.r() - S(22), r.y + S(3), S(20), r.h - S(6)};
}

R Win::valueBox(int id) const {
    R plus = plusBox(id);
    return {plus.x - S(78), plus.y, S(74), plus.h};
}

// ---------------------------------------------------------------------------
// drawing primitives
void Win::fill(HDC dc, const R& r, COLORREF c) {
    RECT rc = {r.x, r.y, r.r(), r.b()};
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &rc, b);
    DeleteObject(b);
}

void Win::rule(HDC dc, int x0, int x1, int y, COLORREF c) {
    RECT rc = {x0, y, x1, y + 1};
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &rc, b);
    DeleteObject(b);
}

void Win::vrule(HDC dc, int x, int y0, int y1, COLORREF c) {
    RECT rc = {x, y0, x + 1, y1};
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &rc, b);
    DeleteObject(b);
}

void Win::box(HDC dc, const R& r, COLORREF c) {
    rule(dc, r.x, r.r(), r.y, c);
    rule(dc, r.x, r.r(), r.b() - 1, c);
    vrule(dc, r.x, r.y, r.b(), c);
    vrule(dc, r.r() - 1, r.y, r.b(), c);
}

void Win::txt(HDC dc, const R& r, const std::wstring& s, HFONT f, COLORREF c, UINT flags) {
    HFONT old = (HFONT)SelectObject(dc, f);
    int obk = SetBkMode(dc, TRANSPARENT);
    COLORREF oc = SetTextColor(dc, c);
    RECT rc = {r.x, r.y, r.r(), r.b()};
    DrawTextW(dc, s.c_str(), (int)s.size(), &rc, flags | DT_NOPREFIX);
    SetTextColor(dc, oc);
    SetBkMode(dc, obk);
    SelectObject(dc, old);
}

void Win::right(HDC dc, const R& r, const std::wstring& s, HFONT f, COLORREF c) {
    txt(dc, r, s, f, c, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

void Win::center(HDC dc, const R& r, const std::wstring& s, HFONT f, COLORREF c) {
    txt(dc, r, s, f, c, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// ---------------------------------------------------------------------------
void Win::drawSection(HDC dc, int y, const wchar_t* num, const wchar_t* zh, const wchar_t* en) {
    R r = rSec_[0];
    r.y = y;
    R rn = {r.x, y, S(26), S(18)};
    txt(dc, rn, num, fMono_, C_ACCENT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    R rz = {r.x + S(28), y, S(150), S(18)};
    txt(dc, rz, zh, fSmallB_, C_TXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    R re = {r.x, y, r.w, S(18)};
    right(dc, re, en, fTiny_, C_FAINT);
    rule(dc, r.x, r.x + r.w, y + S(20), C_EDGE2);
}

void Win::drawHeader(HDC dc) {
    fill(dc, rHeader_, C_HEADER);
    fill(dc, R{0, 0, S(4), rHeader_.h}, C_ACCENT);
    rule(dc, 0, rHeader_.w, rHeader_.b() - 1, C_EDGE);

    R t = {S(24), S(11), S(420), S(30)};
    txt(dc, t, L"DXF \x2192 GDS II", fTitle_, C_TXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    R sub = {S(26), S(40), S(460), S(18)};
    txt(dc, sub, L"光刻版图转换器  ·  MASK LAYOUT CONVERTER", fTiny_, C_DIM,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // spec chips, right aligned
    const wchar_t* chips[] = {L"GDSII STREAM 6", L"WIN64 NATIVE", L"v1.0"};
    int cw[] = {S(112), S(92), S(44)};
    int x = rHeader_.r() - S(20);
    for (int i = 2; i >= 0; --i) {
        x -= cw[i];
        R chip = {x, S(20), cw[i], S(24)};
        box(dc, chip, C_EDGE2);
        center(dc, chip, chips[i], fTiny_, C_DIM);
        x -= S(8);
    }
}

void Win::drawButton(HDC dc, const R& r, const std::wstring& label, const std::wstring& sub,
                     bool primary, bool enabled) {
    bool hot = r.hit(cursorX_, cursorY_);
    COLORREF bg = primary ? (hot && enabled ? C_ACCENT_L : C_ACCENT) : (hot ? C_ROW : C_PANE2);
    COLORREF fg = primary ? C_BG : (enabled ? C_TXT : C_FAINT);
    if (!enabled) {
        bg = C_PANE2;
        fg = C_FAINT;
    }
    fill(dc, r, bg);
    COLORREF border;
    if (!enabled) border = C_EDGE2;
    else if (primary) border = hot ? C_ACCENT_L : C_ACCENT;
    else border = hot ? C_EDGE : C_EDGE2;
    box(dc, r, border);
    R tl = {r.x + S(12), r.y, r.w - S(24), r.h};
    txt(dc, tl, label, primary ? fBtn_ : fSmallB_, fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (!sub.empty()) {
        R sr = {r.x, r.y, r.w - S(12), r.h};
        right(dc, sr, sub, fMono_, primary ? RGB(70, 46, 12) : C_FAINT);
    }
}

void Win::drawSource(HDC dc) {
    fill(dc, rSrc_, C_PANE2);
    box(dc, rSrc_, C_EDGE);
    if (hasDoc_) {
        R badge = {rSrc_.r() - S(44), rSrc_.y + S(9), S(34), S(17)};
        fill(dc, badge, C_ACCENT_D);
        center(dc, badge, L"DXF", fTiny_, RGB(20, 20, 20));

        R nm = {rSrc_.x + S(10), rSrc_.y + S(7), rSrc_.w - S(62), S(20)};
        txt(dc, nm, baseName(inPath_), fBodyB_, C_TXT,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        R pt = {rSrc_.x + S(10), rSrc_.y + S(29), rSrc_.w - S(20), S(18)};
        txt(dc, pt, parentPath(inPath_), fTiny_, C_DIM,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
    } else {
        R nm = {rSrc_.x + S(10), rSrc_.y + S(9), rSrc_.w - S(20), S(22)};
        txt(dc, nm, L"未加载文件", fBody_, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        R pt = {rSrc_.x + S(10), rSrc_.y + S(31), rSrc_.w - S(20), S(18)};
        txt(dc, pt, L"将 .dxf 拖入此窗口，或点击下方按钮", fTiny_, C_FAINT,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    rule(dc, rSrc_.x + S(10), rSrc_.r() - S(10), rSrc_.y + S(24), C_EDGE2);
}

void Win::drawStepper(HDC dc, int id, const std::wstring& label, const std::wstring& value,
                      bool enabled) {
    const R& r = rSteps_[id];
    R lbl = {r.x, r.y, r.w - S(126), r.h};
    txt(dc, lbl, label, fSmall_, enabled ? C_DIM : C_FAINT,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    R m = minusBox(id), v = valueBox(id), p = plusBox(id);
    bool hovM = enabled && m.hit(cursorX_, cursorY_);
    bool hovP = enabled && p.hit(cursorX_, cursorY_);
    fill(dc, m, hovM ? C_ROW : C_PANE2);
    box(dc, m, C_EDGE2);
    center(dc, m, L"\x2212", fSmall_, enabled ? C_TXT : C_FAINT);
    fill(dc, p, hovP ? C_ROW : C_PANE2);
    box(dc, p, C_EDGE2);
    center(dc, p, L"+", fSmall_, enabled ? C_TXT : C_FAINT);
    fill(dc, v, C_HEADER);
    box(dc, v, C_EDGE2);
    center(dc, v, value, fMono_, enabled ? C_ACCENT : C_FAINT);
}

void Win::drawToggle(HDC dc, const R& r, const std::wstring& label, bool on) {
    R lbl = {r.x, r.y, r.w - S(60), r.h};
    txt(dc, lbl, label, fSmall_, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    R sw = {r.r() - S(44), r.y + S(2), S(44), S(20)};
    fill(dc, sw, on ? C_ACCENT_D : C_PANE2);
    box(dc, sw, on ? C_ACCENT : C_EDGE2);
    R knob = {on ? sw.r() - S(19) : sw.x + S(2), sw.y + S(2), S(16), sw.h - S(4)};
    fill(dc, knob, on ? C_ACCENT : C_FAINT);
    R st = {sw.x - S(48), r.y, S(42), r.h};
    right(dc, st, on ? L"ON" : L"OFF", fMono_, on ? C_ACCENT : C_FAINT);
}

void Win::drawLayerList(HDC dc) {
    fill(dc, rList_, C_PANE2);
    box(dc, rList_, C_EDGE);
    int rowH = S(21);
    int rows = std::max(1, (rList_.h - S(4)) / rowH);
    int total = (int)layers_.size();
    int maxScroll = std::max(0, total - rows);
    layerScroll_ = std::min(layerScroll_, maxScroll);
    layerScroll_ = std::max(layerScroll_, 0);

    if (layers_.empty()) {
        R e = {rList_.x, rList_.y, rList_.w, rList_.h};
        center(dc, e, L"无图层 · NO LAYERS", fTiny_, C_FAINT);
        return;
    }
    for (int i = 0; i < rows; ++i) {
        int idx = layerScroll_ + i;
        if (idx >= total) break;
        R row = {rList_.x + 1, rList_.y + 1 + i * rowH, rList_.w - 2, rowH};
        bool sel = (idx == selLayer_);
        bool hot = row.hit(cursorX_, cursorY_);
        if (sel) {
            fill(dc, row, C_SEL);
            fill(dc, R{row.x, row.y, S(2), row.h}, C_ACCENT);
        } else if (hot) {
            fill(dc, row, C_ROW);
        }
        const conv::LayerMapping& m = layers_[idx];
        R chip = {row.x + S(8), row.cy() - S(4), S(8), S(8)};
        fill(dc, chip, C_TEAL);
        R nm = {row.x + S(22), row.y, row.w - S(110), row.h};
        txt(dc, nm, toW(m.name), fBody_, sel ? C_TXT : C_DIM,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        R num = {row.r() - S(102), row.y, S(56), row.h};
        right(dc, num, fmt(L"L %d", m.layer), fMono_, sel ? C_ACCENT : C_FAINT);
        R dt = {row.r() - S(46), row.y, S(38), row.h};
        right(dc, dt, fmt(L"D %d", m.datatype), fMono_, C_FAINT);
    }
    if (maxScroll > 0) {
        int trackH = rList_.h - S(4);
        int thumbH = std::max(S(18), trackH * rows / total);
        int thumbY = rList_.y + S(2) + (trackH - thumbH) * layerScroll_ /
                                          std::max(1, maxScroll);
        fill(dc, R{rList_.r() - S(5), rList_.y + S(2), S(3), trackH}, C_PANE);
        fill(dc, R{rList_.r() - S(5), thumbY, S(3), thumbH}, C_EDGE);
    }
}

void Win::drawPanel(HDC dc) {
    fill(dc, rPanel_, C_PANE);
    vrule(dc, rPanel_.r() - 1, rPanel_.y, rPanel_.b(), C_EDGE);

    drawSection(dc, rSec_[0].y, L"01", L"源文件", L"SOURCE");
    drawSource(dc);
    drawButton(dc, rPick_, L"选择 DXF 文件", L"...", false, true);

    drawSection(dc, rSec_[1].y, L"02", L"转换参数", L"PARAMETERS");

    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.3f", opt_.dbUnitUm);
    drawStepper(dc, ST_DB, L"数据库单位 (µm)", toW(buf), true);
    std::snprintf(buf, sizeof(buf), "%.2f", opt_.pathWidthUm);
    drawStepper(dc, ST_WIDTH, L"开放线宽 (µm)", toW(buf), true);
    std::snprintf(buf, sizeof(buf), "%.2f", opt_.tolUm);
    drawStepper(dc, ST_TOL, L"弧线精度 (µm)", toW(buf), true);
    drawStepper(dc, ST_UNITS, L"图形单位", toW(conv::unitModeName(opt_.unitMode)), true);
    drawToggle(dc, rTgl_, L"输出文字 (TEXT)", opt_.emitText);

    drawSection(dc, rSec_[2].y, L"03", L"图层映射", L"LAYER MAP");
    drawLayerList(dc);

    bool sel = selLayer_ >= 0 && selLayer_ < (int)layers_.size();
    drawStepper(dc, ST_LAYER, L"GDS 图层号", sel ? fmt(L"%d", layers_[selLayer_].layer) : L"—", sel);
    drawStepper(dc, ST_DT, L"数据类型", sel ? fmt(L"%d", layers_[selLayer_].datatype) : L"—",
                sel);

    drawButton(dc, rConvert_, hasDoc_ ? L"转换并导出 GDS" : L"转换并导出 GDS",
               hasDoc_ ? L"\x2192" : L"", true, hasDoc_);

    std::wstring outInfo = outPath_.empty() ? L"输出 · 未指定" : L"输出 · " + baseName(outPath_);
    R ol = {rOutLine_.x, rOutLine_.y, rOutLine_.w - S(154), rOutLine_.h};
    txt(dc, ol, outInfo, fTiny_, C_FAINT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    drawButton(dc, rSaveAs_, L"另存为", L"", false, hasDoc_);
    drawButton(dc, rReveal_, L"目录", L"", false, hasDoc_);
}

void Win::drawDropZone(HDC dc) {
    R z = {rView_.x + S(40), rView_.y + S(40), rView_.w - S(80), rView_.h - S(80)};
    if (z.w < S(60) || z.h < S(40)) return;
    R inner = {z.x + S(1), z.y + S(1), z.w - S(2), z.h - S(2)};
    box(dc, z, C_EDGE2);
    box(dc, inner, C_PANE2);
    center(dc, R{z.x, z.cy() - S(28), z.w, S(24)}, L"拖放 DXF 文件到窗口", fH1_, C_DIM);
    center(dc, R{z.x, z.cy() - S(2), z.w, S(20)}, L"DROP A .DXF DRAWING HERE", fMono_, C_FAINT);
    center(dc, R{z.x, z.cy() + S(26), z.w, S(20)}, L"或点击左侧「选择 DXF 文件」", fTiny_,
           C_FAINT);
}

void Win::drawGrid(HDC dc, const R& view) {
    if (zoom_ <= 0.0) return;
    double target = S(84) / zoom_;  // world units between major lines
    double e = std::floor(std::log10(std::max(1e-12, target)));
    double base = std::pow(10.0, e);
    double m = target / base;
    double step = base * (m < 1.5 ? 1.0 : (m < 3.5 ? 2.0 : (m < 7.5 ? 5.0 : 10.0)));
    double minor = step / 5.0;

    double x0 = viewX_ - (double)(view.w) / 2.0 / zoom_;
    double x1 = viewX_ + (double)(view.w) / 2.0 / zoom_;
    double y0 = viewY_ - (double)(view.h) / 2.0 / zoom_;
    double y1 = viewY_ + (double)(view.h) / 2.0 / zoom_;

    // minor
    if (minor * zoom_ > 6.0) {
        for (double x = std::floor(x0 / minor) * minor; x <= x1; x += minor) {
            int sx = px(x);
            if (sx <= view.x || sx >= view.r()) continue;
            vrule(dc, sx, view.y, view.b(), C_GRID);
        }
        for (double y = std::floor(y0 / minor) * minor; y <= y1; y += minor) {
            int sy = py(y);
            if (sy <= view.y || sy >= view.b()) continue;
            rule(dc, view.x, view.r(), sy, C_GRID);
        }
    }
    // major
    for (double x = std::floor(x0 / step) * step; x <= x1; x += step) {
        int sx = px(x);
        if (sx <= view.x || sx >= view.r()) continue;
        vrule(dc, sx, view.y, view.b(), C_GRID2);
    }
    for (double y = std::floor(y0 / step) * step; y <= y1; y += step) {
        int sy = py(y);
        if (sy <= view.y || sy >= view.b()) continue;
        rule(dc, view.x, view.r(), sy, C_GRID2);
    }
    // axes
    if (py(0) > view.y && py(0) < view.b()) rule(dc, view.x, view.r(), py(0), RGB(52, 44, 26));
    if (px(0) > view.x && px(0) < view.r()) vrule(dc, px(0), view.y, view.b(), RGB(52, 44, 26));
}

void Win::drawShapes(HDC dc, const R& view) {
    if (res_.preview.empty()) return;
    int clip = SaveDC(dc);
    IntersectClipRect(dc, view.x, view.y, view.r(), view.b());

    const int maxShapes = 60000;
    int drawn = 0;
    std::vector<POINT> pts;
    for (const conv::PreviewPath& p : res_.preview) {
        if (++drawn > maxShapes) break;
        if (p.pts.size() < 2) continue;
        pts.clear();
        pts.reserve(p.pts.size());
        bool inside = false;
        for (const dxf::Vec2& v : p.pts) {
            int sx = px(v.x), sy = py(v.y);
            if (sx > view.x - 4000 && sx < view.r() + 4000 && sy > view.y - 4000 &&
                sy < view.b() + 4000) {
                inside = true;
            }
            pts.push_back(POINT{sx, sy});
        }
        if (!inside) continue;
        COLORREF fg = C_TEAL;
        COLORREF bgc = RGB(20, 38, 37);
        if (p.closed) {
            HBRUSH br = CreateSolidBrush(bgc);
            HPEN pn = CreatePen(PS_SOLID, 1, fg);
            HGDIOBJ ob = SelectObject(dc, br);
            HGDIOBJ op = SelectObject(dc, pn);
            Polygon(dc, pts.data(), (int)pts.size());
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(br);
            DeleteObject(pn);
        } else {
            int wpx = 1;
            if (p.widthUm > 0) wpx = (int)std::lround(p.widthUm * zoom_);
            if (wpx > 5) wpx = 5;
            if (wpx < 1) wpx = 1;
            HPEN pn = CreatePen(PS_SOLID, wpx, RGB(196, 150, 74));
            HGDIOBJ op = SelectObject(dc, pn);
            Polyline(dc, pts.data(), (int)pts.size());
            SelectObject(dc, op);
            DeleteObject(pn);
        }
    }
    RestoreDC(dc, clip);
}

void Win::drawScaleBar(HDC dc, const R& view) {
    if (zoom_ <= 0) return;
    double want = (double)S(120) / zoom_;
    double e = std::floor(std::log10(std::max(1e-12, want)));
    double base = std::pow(10.0, e);
    double m = want / base;
    double len = base * (m < 1.5 ? 1.0 : (m < 3.5 ? 2.0 : (m < 7.5 ? 5.0 : 10.0)));
    int pxLen = (int)std::lround(len * zoom_);
    int x = view.x + S(18);
    int y = view.b() - S(18);
    fill(dc, R{x, y, pxLen, 1}, C_DIM);
    fill(dc, R{x, y - S(4), 1, S(9)}, C_DIM);
    fill(dc, R{x + pxLen - 1, y - S(4), 1, S(9)}, C_DIM);
    std::wstring label;
    if (len >= 1000.0) label = fmt(L"%.4g mm", len / 1000.0);
    else label = fmt(L"%.4g µm", len);
    R lr = {x, y - S(24), S(150), S(16)};
    txt(dc, lr, label, fMono_, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void Win::drawCanvas(HDC dc) {
    fill(dc, rCanvas_, C_VIEW);
    vrule(dc, rCanvas_.x, rCanvas_.y, rCanvas_.b(), C_EDGE);

    // strip
    fill(dc, rStrip_, C_HEADER);
    rule(dc, rStrip_.x, rStrip_.r(), rStrip_.b() - 1, C_EDGE2);
    R pl = {rStrip_.x + S(16), rStrip_.y, S(120), rStrip_.h};
    txt(dc, pl, L"预览 / PREVIEW", fTiny_, C_ACCENT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (hasDoc_) {
        std::wstring info;
        double wmm = (res_.maxX - res_.minX) / 1000.0;
        double hmm = (res_.maxY - res_.minY) / 1000.0;
        if (res_.hasBBox && everConverted_) {
            info = fmt(L"BND %d · PATH %d · TXT %d · SREF %d     %.3f × %.3f mm",
                       res_.stats.boundaries, res_.stats.paths, res_.stats.texts,
                       res_.stats.refs, wmm, hmm);
        } else if (res_.hasBBox) {
            info = fmt(L"FIGURE %d · REF %d     %.3f × %.3f mm", (int)res_.preview.size(),
                       res_.stats.refs, wmm, hmm);
        } else {
            info = L"无几何图形 · EMPTY";
        }
        R ir = {pl.r() + S(10), rStrip_.y, rFit_.x - pl.r() - S(20), rStrip_.h};
        right(dc, ir, info, fMono_, C_DIM);
        drawButton(dc, rFit_, L"适应视图", L"", false, true);
    }

    if (!hasDoc_) {
        drawDropZone(dc);
        return;
    }
    drawGrid(dc, rView_);
    drawShapes(dc, rView_);

    // origin marker
    if (px(0) > rView_.x + 8 && px(0) < rView_.r() - 8 && py(0) > rView_.y + 8 &&
        py(0) < rView_.b() - 8) {
        fill(dc, R{px(0) - S(5), py(0), S(11), 1}, C_ACCENT_D);
        fill(dc, R{px(0), py(0) - S(5), 1, S(11)}, C_ACCENT_D);
        R ol = {px(0) + S(7), py(0) - S(18), S(48), S(14)};
        txt(dc, ol, L"0,0", fTiny_, C_ACCENT_D, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    drawScaleBar(dc, rView_);

    if (res_.previewTruncated) {
        R tr = {rView_.r() - S(180), rView_.y + S(8), S(170), S(18)};
        right(dc, tr, L"预览已截断 / TRUNCATED", fTiny_, C_RED);
    }
}

void Win::drawLog(HDC dc) {
    fill(dc, rLog_, C_PANE2);
    rule(dc, rLog_.x, rLog_.r(), rLog_.y, C_EDGE);
    vrule(dc, rLogTitle_.r() - 1, rLog_.y, rLog_.b(), C_EDGE2);
    R t = {rLogTitle_.x + S(18), rLog_.y + S(12), rLogTitle_.w - S(30), S(16)};
    txt(dc, t, L"LOG", fMono_, C_ACCENT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    R t2 = {rLogTitle_.x + S(18), rLog_.y + S(30), rLogTitle_.w - S(30), S(16)};
    txt(dc, t2, fmt(L"%d 条", (int)log_.size()), fTiny_, C_FAINT,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    int lineH = S(15);
    int maxLines = std::max(1, (rLog_.h - S(12)) / lineH);
    int n = (int)log_.size();
    int first = std::max(0, n - maxLines);
    int y = rLog_.y + S(7);
    for (int i = first; i < n; ++i) {
        R lr = {rLogTitle_.r() + S(14), y, rLog_.w - rLogTitle_.w - S(30), lineH};
        bool warn = log_[i].find("warning") != std::string::npos ||
                    log_[i].find("skip") != std::string::npos;
        txt(dc, lr, toW(log_[i]), fTiny_, warn ? C_ACCENT : C_DIM,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        y += lineH;
    }
}

void Win::drawStatus(HDC dc) {
    fill(dc, rStatus_, C_HEADER);
    rule(dc, 0, rStatus_.w, rStatus_.y, C_EDGE);
    fill(dc, R{S(14), rStatus_.cy() - S(3), S(6), S(6)}, statusColor_);
    R st = {S(28), rStatus_.y, rStatus_.w / 2, rStatus_.h};
    txt(dc, st, status_, fSmall_, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    R rt = {rStatus_.w / 2, rStatus_.y, rStatus_.w / 2 - S(16), rStatus_.h};
    std::wstring spec = fmt(L"GDSII · DB UNIT %g µm · TOP", opt_.dbUnitUm);
    right(dc, rt, spec, fMono_, C_FAINT);
}

void Win::paint(HDC dc, const R& client) {
    fill(dc, client, C_BG);
    drawHeader(dc);
    drawPanel(dc);
    drawCanvas(dc);
    drawLog(dc);
    drawStatus(dc);
}

// ---------------------------------------------------------------------------
int Win::hoverKey(int x, int y) const {
    if (rPick_.hit(x, y)) return 1;
    if (rConvert_.hit(x, y)) return 2;
    if (rSaveAs_.hit(x, y)) return 3;
    if (rReveal_.hit(x, y)) return 4;
    if (rFit_.hit(x, y)) return 5;
    if (rTgl_.hit(x, y)) return 6;
    if (rList_.hit(x, y)) {
        int rowH = S(21);
        return 100 + (y - rList_.y - 1) / std::max(1, rowH);
    }
    for (int id = 0; id < ST_COUNT; ++id) {
        if ((id == ST_LAYER || id == ST_DT) && selLayer_ < 0) continue;
        if (minusBox(id).hit(x, y)) return 200 + id * 2;
        if (plusBox(id).hit(x, y)) return 200 + id * 2 + 1;
    }
    if (rView_.hit(x, y)) return 500;
    return 0;
}

void Win::setStatus(const std::wstring& s, COLORREF c) {
    status_ = s;
    statusColor_ = c;
    invalidate();
}

void Win::fitView() {
    if (!res_.hasBBox) {
        viewX_ = viewY_ = 0;
        zoom_ = 1.0;
        return;
    }
    double w = std::max(1e-9, res_.maxX - res_.minX);
    double h = std::max(1e-9, res_.maxY - res_.minY);
    int vw = std::max(50, rView_.w - S(50));
    int vh = std::max(50, rView_.h - S(50));
    zoom_ = std::min((double)vw / w, (double)vh / h);
    viewX_ = (res_.minX + res_.maxX) * 0.5;
    viewY_ = (res_.minY + res_.maxY) * 0.5;
    needFit_ = false;
}

void Win::loadFile(const std::wstring& widePath) {
    std::string path = platToUtf8(widePath);
    dxf::Doc d;
    std::string err;
    if (!d.load(path, &err)) {
        setStatus(L"打开失败 · " + toW(err), C_RED);
        MessageBoxW(hwnd_, (L"无法读取该 DXF：\n" + toW(err)).c_str(), L"DXF 读取失败",
                    MB_ICONWARNING | MB_OK);
        return;
    }
    doc_ = std::move(d);
    hasDoc_ = true;
    inPath_ = path;
    outPath_ = replaceExt(path, ".gds");
    selLayer_ = 0;
    layerScroll_ = 0;
    conv::buildLayerMap(doc_, layers_);
    selLayer_ = 0;
    for (size_t i = 0; i < layers_.size(); ++i) {
        if (layers_[i].count > 0) {
            selLayer_ = (int)i;
            break;
        }
    }
    needFit_ = true;
    everConverted_ = false;
    log_.clear();
    setStatus(L"准备解析 · LOADING", C_ACCENT);
    // Defer the analysis so the window paints first.
    PostMessageW(hwnd_, WM_APP + 1, 0, 0);
}

void Win::refreshLayersFromResult() {
    for (const conv::LayerMapping& rm : res_.layers) {
        for (conv::LayerMapping& lm : layers_) {
            if (lm.name == rm.name) {
                lm.count = rm.count;
                break;
            }
        }
    }
}

void Win::runConvert(bool write) {
    if (!hasDoc_) return;
    opt_.dryRun = !write;
    opt_.layerOverrides.clear();
    for (const conv::LayerMapping& m : layers_) {
        conv::LayerOverride o;
        o.name = m.name;
        o.layer = m.layer;
        o.datatype = m.datatype;
        opt_.layerOverrides.push_back(o);
    }
    setStatus(write ? L"正在转换 · CONVERTING" : L"解析中 · ANALYZING", C_ACCENT);
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);

    conv::Result r;
    bool ok = conv::convert(doc_, opt_, outPath_, r);
    res_ = r;
    if (!r.log.empty()) log_ = r.log;
    refreshLayersFromResult();

    if (!ok) {
        setStatus(L"转换失败 · " + toW(r.error), C_RED);
        if (write) {
            MessageBoxW(hwnd_, (L"转换失败：\n" + toW(r.error)).c_str(), L"转换失败",
                        MB_ICONERROR | MB_OK);
        }
        invalidate();
        return;
    }
    if (write) {
        everConverted_ = true;
        setStatus(fmt(L"已导出 · %s  ·  %d 个边界 / %d 条路径 / %d 个文字",
                      baseName(outPath_).c_str(), r.stats.boundaries, r.stats.paths,
                      r.stats.texts),
                  C_GREEN);
    } else {
        setStatus(fmt(L"已解析 · %.3f × %.3f mm · %d 个图形",
                      (r.maxX - r.minX) / 1000.0, (r.maxY - r.minY) / 1000.0,
                      (int)r.preview.size()),
                  C_TEAL);
    }
    if (needFit_) fitView();
    invalidate();
}

void Win::adjust(int id, int dir) {
    switch (id) {
        case ST_DB: {
            int i = indexOf(kDbUnits, 4, opt_.dbUnitUm, 1e-9);
            i = std::max(0, std::min(3, i + dir));
            opt_.dbUnitUm = kDbUnits[i];
            break;
        }
        case ST_WIDTH: {
            int i = indexOf(kWidths, 6, opt_.pathWidthUm, 1e-9);
            i = std::max(0, std::min(5, i + dir));
            opt_.pathWidthUm = kWidths[i];
            break;
        }
        case ST_TOL: {
            int i = indexOf(kTols, 6, opt_.tolUm, 1e-9);
            i = std::max(0, std::min(5, i + dir));
            opt_.tolUm = kTols[i];
            break;
        }
        case ST_UNITS: {
            int m = (opt_.unitMode + dir + conv::UNIT_COUNT) % conv::UNIT_COUNT;
            opt_.unitMode = m;
            break;
        }
        case ST_LAYER: {
            if (selLayer_ < 0 || selLayer_ >= (int)layers_.size()) return;
            int v = layers_[selLayer_].layer + dir;
            if (v < 0) v = 255;
            if (v > 255) v = 0;
            layers_[selLayer_].layer = v;
            break;
        }
        case ST_DT: {
            if (selLayer_ < 0 || selLayer_ >= (int)layers_.size()) return;
            int v = layers_[selLayer_].datatype + dir;
            if (v < 0) v = 255;
            if (v > 255) v = 0;
            layers_[selLayer_].datatype = v;
            break;
        }
        default:
            return;
    }
    if (hasDoc_) runConvert(false);
    invalidate();
}

void Win::openDialog() {
    wchar_t file[1024] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter =
        L"DXF 图元文件 (*.dxf)\0*.dxf\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = 1024;
    ofn.lpstrTitle = L"选择 DXF 文件";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) loadFile(file);
}

void Win::saveAsDialog() {
    if (!hasDoc_) return;
    std::wstring name = baseName(outPath_);
    wchar_t file[1024];
    wcsncpy(file, name.c_str(), 1023);
    file[1023] = 0;
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"GDSII 版图 (*.gds)\0*.gds\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = 1024;
    ofn.lpstrTitle = L"导出 GDSII";
    ofn.lpstrDefExt = L"gds";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return;
    std::wstring dir = parentPath(outPath_);
    outPath_ = platToUtf8((dir.empty() ? std::wstring() : dir + L"\\") + std::wstring(file));
    runConvert(true);
}

void Win::revealOutput() {
    if (outPath_.empty()) return;
    std::wstring w = platToWide(outPath_);
    std::wstring args = L"/select,\"" + w + L"\"";
    ShellExecuteW(hwnd_, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
LRESULT Win::handle(UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_CREATE: {
            createGdi();
            DragAcceptFiles(hwnd_, TRUE);
            BOOL dark = TRUE;
            DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
            DwmSetWindowAttribute(hwnd_, 19, &dark, sizeof(dark));
            layout();
            return 0;
        }
        case WM_SIZE:
            layout();
            if (needFit_) fitView();
            invalidate();
            return 0;
        case WM_GETMINMAXINFO: {
            MINMAXINFO* mmi = (MINMAXINFO*)l;
            mmi->ptMinTrackSize.x = S(1040);
            mmi->ptMinTrackSize.y = S(740);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd_, &ps);
            RECT crc = {0, 0, 0, 0};
            GetClientRect(hwnd_, &crc);
            R client = {0, 0, crc.right - crc.left, crc.bottom - crc.top};
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, std::max(1, client.w), std::max(1, client.h));
            HGDIOBJ old = SelectObject(mem, bmp);
            paint(mem, client);
            BitBlt(dc, 0, 0, client.w, client.h, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
            cursorX_ = x;
            cursorY_ = y;
            if (panning_) {
                double dx = (double)(x - dragFrom_.x);
                double dy = (double)(y - dragFrom_.y);
                viewX_ = dragViewX_ - dx / zoom_;
                viewY_ = dragViewY_ + dy / zoom_;
                invalidate();
                return 0;
            }
            int hk = hoverKey(x, y);
            if (hk != hover_) {
                hover_ = hk;
                invalidate();
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            cursorX_ = cursorY_ = -1;
            invalidate();
            return 0;
        case WM_LBUTTONDOWN: {
            int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
            SetCapture(hwnd_);
            if (rPick_.hit(x, y)) {
                openDialog();
            } else if (rConvert_.hit(x, y)) {
                if (hasDoc_) {
                    runConvert(true);
                } else {
                    openDialog();
                }
            } else if (rSaveAs_.hit(x, y)) {
                saveAsDialog();
            } else if (rReveal_.hit(x, y)) {
                revealOutput();
            } else if (rFit_.hit(x, y)) {
                fitView();
                invalidate();
            } else if (rTgl_.hit(x, y)) {
                opt_.emitText = !opt_.emitText;
                if (hasDoc_) runConvert(false);
                invalidate();
            } else if (rList_.hit(x, y)) {
                int rowH = S(21);
                int idx = layerScroll_ + (y - rList_.y - 1) / rowH;
                if (idx >= 0 && idx < (int)layers_.size()) {
                    selLayer_ = idx;
                    invalidate();
                }
            } else {
                bool hitStep = false;
                for (int id = 0; id < ST_COUNT && !hitStep; ++id) {
                    if (id == ST_LAYER || id == ST_DT) {
                        if (selLayer_ < 0) continue;
                    }
                    if (minusBox(id).hit(x, y)) {
                        adjust(id, -1);
                        pressedStep_ = id;
                        pressedSign_ = -1;
                        SetTimer(hwnd_, 1, 320, nullptr);
                        hitStep = true;
                    } else if (plusBox(id).hit(x, y)) {
                        adjust(id, +1);
                        pressedStep_ = id;
                        pressedSign_ = +1;
                        SetTimer(hwnd_, 1, 320, nullptr);
                        hitStep = true;
                    }
                    if (hitStep) repeating_ = false;
                }
                if (!hitStep && rView_.hit(x, y)) {
                    panning_ = true;
                    dragFrom_ = POINT{x, y};
                    dragViewX_ = viewX_;
                    dragViewY_ = viewY_;
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                }
            }
            return 0;
        }
        case WM_LBUTTONUP:
            ReleaseCapture();
            panning_ = false;
            if (pressedStep_ >= 0) {
                KillTimer(hwnd_, 1);
                pressedStep_ = -1;
            }
            return 0;
        case WM_TIMER:
            if (w == 1 && pressedStep_ >= 0) {
                if (!repeating_) {
                    repeating_ = true;
                    SetTimer(hwnd_, 1, 70, nullptr);
                } else {
                    adjust(pressedStep_, pressedSign_);
                }
            }
            return 0;
        case WM_MOUSEWHEEL: {
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(hwnd_, &p);
            int delta = GET_WHEEL_DELTA_WPARAM(w);
            if (rList_.hit(p.x, p.y)) {
                int rowH = S(21);
                int rows = std::max(1, (rList_.h - S(4)) / rowH);
                int maxScroll = std::max(0, (int)layers_.size() - rows);
                layerScroll_ -= (delta > 0 ? 1 : -1) * 2;
                layerScroll_ = std::max(0, std::min(maxScroll, layerScroll_));
                invalidate();
                return 0;
            }
            if (rView_.hit(p.x, p.y) && hasDoc_) {
                double factor = delta > 0 ? 1.15 : 1.0 / 1.15;
                double wx = viewX_ + (double)(p.x - rView_.cx()) / zoom_;
                double wy = viewY_ - (double)(p.y - rView_.cy()) / zoom_;
                zoom_ = std::max(1e-7, std::min(1e7, zoom_ * factor));
                viewX_ = wx - (double)(p.x - rView_.cx()) / zoom_;
                viewY_ = wy + (double)(p.y - rView_.cy()) / zoom_;
                invalidate();
                return 0;
            }
            return 0;
        }
        case WM_DROPFILES: {
            HDROP hd = (HDROP)w;
            wchar_t buf[1024];
            if (DragQueryFileW(hd, 0, buf, 1024)) loadFile(buf);
            DragFinish(hd);
            return 0;
        }
        case WM_SETCURSOR: {
            if (LOWORD(l) == HTCLIENT) {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(hwnd_, &p);
                bool clickable = rPick_.hit(p.x, p.y) || rConvert_.hit(p.x, p.y) ||
                                 rSaveAs_.hit(p.x, p.y) || rReveal_.hit(p.x, p.y) ||
                                 rFit_.hit(p.x, p.y) || rTgl_.hit(p.x, p.y) || rList_.hit(p.x, p.y);
                for (int id = 0; id < ST_COUNT && !clickable; ++id) {
                    if ((id == ST_LAYER || id == ST_DT) && selLayer_ < 0) continue;
                    if (minusBox(id).hit(p.x, p.y) || plusBox(id).hit(p.x, p.y)) clickable = true;
                }
                SetCursor(LoadCursorW(nullptr, clickable ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        }
        case WM_APP + 1:
            if (hasDoc_) runConvert(false);
            return 0;
        case WM_KEYDOWN:
            if (w == 'O' && (GetKeyState(VK_CONTROL) & 0x8000)) openDialog();
            if (w == VK_F5 && hasDoc_) runConvert(true);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd_, 1);
            destroyGdi();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd_, m, w, l);
}

LRESULT CALLBACK Win::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Win* self = (Win*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)l;
        self = (Win*)cs->lpCreateParams;
        self->hwnd_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    }
    if (!self) return DefWindowProcW(h, m, w, l);
    return self->handle(m, w, l);
}

int Win::create(HINSTANCE inst, int showCmd, const std::wstring& initialPath) {
    inst_ = inst;
    SetProcessDPIAware();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = Win::proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kClass;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = wc.hIcon;
    if (!RegisterClassExW(&wc)) return 1;

    int w = S(1240), h = S(830);
    RECT wr = {0, 0, w, h};
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND hwnd = CreateWindowExW(0, kClass, kTitle, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                CW_USEDEFAULT, wr.right - wr.left, wr.bottom - wr.top, nullptr,
                                nullptr, inst, this);
    if (!hwnd) return 2;
    ShowWindow(hwnd, showCmd);
    UpdateWindow(hwnd);
    if (!initialPath.empty()) loadFile(initialPath);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

}  // namespace

int run(HINSTANCE inst, int showCmd, const std::wstring& initialPath) {
    Win w;
    return w.create(inst, showCmd, initialPath);
}

}  // namespace ui
