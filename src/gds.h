// gds.h - GDSII stream (version 6) writer.
//
// Only the records needed for 2D mask/layout output are emitted:
// BOUNDARY, PATH, SREF, TEXT. Coordinates are passed in database units.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace gds {

class Writer {
public:
    Writer() = default;
    ~Writer();
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;

    // dbUnitUm: size of one database unit in micrometres (0.001 = 1 nm).
    bool open(const std::string& path, const std::string& libName, double dbUnitUm,
              std::string* err);

    void beginStruct(const std::string& name);
    void endStruct();

    void boundary(int layer, int datatype, const std::vector<int64_t>& xy);
    void path(int layer, int datatype, int64_t widthDb, const std::vector<int64_t>& xy);
    void sref(const std::string& cell, int64_t x, int64_t y, double mag, double angleDeg,
              bool reflect);
    void text(int layer, int texttype, int64_t x, int64_t y, const std::string& s, double mag,
              double angleDeg);

    bool close();
    bool ok() const { return f_ != nullptr && !failed_; }
    bool overflowed() const { return overflow_; }
    double dbUnitUm() const { return dbUnitUm_; }
    int64_t toDb(double um) const;

private:
    void rec(int rectype, int datatype, const void* data, size_t bytes);
    void recNone(int rectype);
    void recI16(int rectype, int value);
    void recI16x(int rectype, const std::vector<int>& values);
    void recI32(int rectype, int64_t value);
    void recReal8(int rectype, double value);
    void recStr(int rectype, const std::string& s);
    void recI32List(int rectype, const std::vector<int64_t>& xy);
    void writeDates(int rectype);
    void beginLibStruct();

    FILE* f_ = nullptr;
    double dbUnitUm_ = 0.001;
    bool failed_ = false;
    bool overflow_ = false;
    bool inStruct_ = false;
    std::vector<uint8_t> buf_;
};

// Encodes a double into the 8-byte GDSII excess-64 real format.
void encodeReal8(double v, uint8_t out[8]);

}  // namespace gds
