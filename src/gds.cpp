// gds.cpp - GDSII stream writer.
#include "gds.h"

#include <cmath>
#include <cstring>
#include <ctime>

#include "plat.h"

namespace gds {
namespace {

enum Rectype {
    R_HEADER = 0x00,
    R_BGNLIB = 0x01,
    R_LIBNAME = 0x02,
    R_UNITS = 0x03,
    R_ENDLIB = 0x04,
    R_BGNSTR = 0x05,
    R_STRNAME = 0x06,
    R_ENDSTR = 0x07,
    R_BOUNDARY = 0x08,
    R_PATH = 0x09,
    R_SREF = 0x0A,
    R_TEXT = 0x0C,
    R_LAYER = 0x0D,
    R_DATATYPE = 0x0E,
    R_WIDTH = 0x0F,
    R_XY = 0x10,
    R_ENDEL = 0x11,
    R_SNAME = 0x12,
    R_TEXTTYPE = 0x16,
    R_PRESENTATION = 0x17,
    R_STRING = 0x19,
    R_STRANS = 0x1A,
    R_MAG = 0x1B,
    R_ANGLE = 0x1C,
    R_PATHTYPE = 0x21,
};

enum DType {
    D_NONE = 0,
    D_BITARRAY = 1,
    D_INT16 = 2,
    D_INT32 = 3,
    D_REAL8 = 5,
    D_ASCII = 6,
};

void putI16(std::vector<uint8_t>& b, int v) {
    b.push_back((uint8_t)((v >> 8) & 0xFF));
    b.push_back((uint8_t)(v & 0xFF));
}

void putI32(std::vector<uint8_t>& b, int64_t v) {
    b.push_back((uint8_t)((v >> 24) & 0xFF));
    b.push_back((uint8_t)((v >> 16) & 0xFF));
    b.push_back((uint8_t)((v >> 8) & 0xFF));
    b.push_back((uint8_t)(v & 0xFF));
}

int clampI32(int64_t v, bool* of) {
    if (v > 2147483647LL) {
        *of = true;
        return 2147483647;
    }
    if (v < -2147483648LL) {
        *of = true;
        return -2147483647 - 1;
    }
    return (int)v;
}

}  // namespace

void encodeReal8(double v, uint8_t out[8]) {
    std::memset(out, 0, 8);
    if (v == 0.0) return;
    bool neg = v < 0.0;
    double a = std::fabs(v);
    int exp = 64;
    while (a >= 1.0) {
        a /= 16.0;
        ++exp;
    }
    while (a < 1.0 / 16.0) {
        a *= 16.0;
        --exp;
    }
    // a is now in [1/16, 1)
    const double two56 = 72057594037927936.0;  // 2^56
    uint64_t m = (uint64_t)(a * two56 + 0.5);
    if (m >= (1ULL << 56)) {
        m >>= 4;
        ++exp;
    }
    if (exp < 0) exp = 0;
    if (exp > 127) exp = 127;
    out[0] = (uint8_t)((neg ? 0x80 : 0) | exp);
    for (int i = 0; i < 7; ++i) {
        out[1 + i] = (uint8_t)((m >> (48 - 8 * i)) & 0xFF);
    }
}

Writer::~Writer() {
    if (f_) std::fclose(f_);
    f_ = nullptr;
}

int64_t Writer::toDb(double um) const {
    return (int64_t)std::llround(um / dbUnitUm_);
}

bool Writer::open(const std::string& path, const std::string& libName, double dbUnitUm,
                  std::string* err) {
    dbUnitUm_ = dbUnitUm > 0.0 ? dbUnitUm : 0.001;
    f_ = platOpen(path, "wb");
    if (!f_) {
        if (err) *err = "cannot create output file: " + path;
        return false;
    }
    buf_.clear();
    // HEADER
    std::vector<uint8_t> h;
    putI16(h, 600);
    rec(R_HEADER, D_INT16, h.data(), h.size());
    writeDates(R_BGNLIB);
    recStr(R_LIBNAME, libName);
    // UNITS: db unit in user units, db unit in metres (user unit = 1 um)
    uint8_t u[16];
    encodeReal8(dbUnitUm_, u);
    encodeReal8(dbUnitUm_ * 1e-6, u + 8);
    rec(R_UNITS, D_REAL8, u, 16);
    return f_ != nullptr;
}

void Writer::writeDates(int rectype) {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    int d[12] = {tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                 tmv.tm_hour,        tmv.tm_min + 1, tmv.tm_sec,
                 tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                 tmv.tm_hour,        tmv.tm_min + 1, tmv.tm_sec};
    std::vector<uint8_t> b;
    b.reserve(24);
    for (int i = 0; i < 12; ++i) putI16(b, d[i]);
    rec(rectype, D_INT16, b.data(), b.size());
}

void Writer::rec(int rectype, int datatype, const void* data, size_t bytes) {
    if (!f_ || failed_) return;
    size_t total = 4 + bytes;
    if (total > 65535) {
        failed_ = true;
        return;
    }
    uint8_t hdr[4] = {(uint8_t)((total >> 8) & 0xFF), (uint8_t)(total & 0xFF), (uint8_t)rectype,
                      (uint8_t)datatype};
    if (std::fwrite(hdr, 1, 4, f_) != 4) failed_ = true;
    if (bytes && std::fwrite(data, 1, bytes, f_) != bytes) failed_ = true;
}

void Writer::recNone(int rectype) { rec(rectype, D_NONE, nullptr, 0); }

void Writer::recI16(int rectype, int value) {
    std::vector<uint8_t> b;
    putI16(b, value);
    rec(rectype, D_INT16, b.data(), b.size());
}

void Writer::recI16x(int rectype, const std::vector<int>& values) {
    std::vector<uint8_t> b;
    for (int v : values) putI16(b, v);
    rec(rectype, D_INT16, b.data(), b.size());
}

void Writer::recI32(int rectype, int64_t value) {
    std::vector<uint8_t> b;
    putI32(b, clampI32(value, &overflow_));
    rec(rectype, D_INT32, b.data(), b.size());
}

void Writer::recReal8(int rectype, double value) {
    uint8_t b[8];
    encodeReal8(value, b);
    rec(rectype, D_REAL8, b, 8);
}

void Writer::recStr(int rectype, const std::string& s) {
    std::vector<uint8_t> b(s.begin(), s.end());
    if (b.size() % 2) b.push_back(0);
    rec(rectype, D_ASCII, b.data(), b.size());
}

void Writer::recI32List(int rectype, const std::vector<int64_t>& xy) {
    std::vector<uint8_t> b;
    b.reserve(xy.size() * 4);
    bool of = false;
    for (int64_t v : xy) putI32(b, clampI32(v, &of));
    if (of) overflow_ = true;
    rec(rectype, D_INT32, b.data(), b.size());
}

void Writer::beginStruct(const std::string& name) {
    writeDates(R_BGNSTR);
    recStr(R_STRNAME, name);
    inStruct_ = true;
}

void Writer::endStruct() {
    recNone(R_ENDSTR);
    inStruct_ = false;
}

void Writer::boundary(int layer, int datatype, const std::vector<int64_t>& xy) {
    recNone(R_BOUNDARY);
    recI16(R_LAYER, layer);
    recI16(R_DATATYPE, datatype);
    recI32List(R_XY, xy);
    recNone(R_ENDEL);
}

void Writer::path(int layer, int datatype, int64_t widthDb, const std::vector<int64_t>& xy) {
    recNone(R_PATH);
    recI16(R_LAYER, layer);
    recI16(R_DATATYPE, datatype);
    recI16(R_PATHTYPE, 0);  // flush ends
    recI32(R_WIDTH, widthDb);
    recI32List(R_XY, xy);
    recNone(R_ENDEL);
}

void Writer::sref(const std::string& cell, int64_t x, int64_t y, double mag, double angleDeg,
                  bool reflect) {
    recNone(R_SREF);
    recStr(R_SNAME, cell);
    if (reflect) recI16(R_STRANS, 0x8000);
    if (std::fabs(mag - 1.0) > 1e-12) recReal8(R_MAG, mag);
    if (std::fabs(angleDeg) > 1e-12) recReal8(R_ANGLE, angleDeg);
    std::vector<int64_t> xy{x, y};
    recI32List(R_XY, xy);
    recNone(R_ENDEL);
}

void Writer::text(int layer, int texttype, int64_t x, int64_t y, const std::string& s, double mag,
                  double angleDeg) {
    if (s.empty()) return;
    recNone(R_TEXT);
    recI16(R_LAYER, layer);
    recI16(R_TEXTTYPE, texttype);
    recI16(R_PRESENTATION, 0);
    if (std::fabs(mag - 1.0) > 1e-12) recReal8(R_MAG, mag);
    if (std::fabs(angleDeg) > 1e-12) recReal8(R_ANGLE, angleDeg);
    std::vector<int64_t> xy{x, y};
    recI32List(R_XY, xy);
    recStr(R_STRING, s);
    recNone(R_ENDEL);
}

bool Writer::close() {
    if (!f_) return false;
    recNone(R_ENDLIB);
    int rc = std::fclose(f_);
    f_ = nullptr;
    return rc == 0 && !failed_;
}

}  // namespace gds
