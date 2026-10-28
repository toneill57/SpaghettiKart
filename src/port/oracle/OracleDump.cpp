// --oracle-dump-at N (FASE 1.6.4). Std-only (OracleDump.h).
#include "OracleDump.h"

#include <cerrno>
#include <clocale>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace {

// %.9g round-trips an f32, %.17g an f64. snprintf follows LC_NUMERIC (Windows: setlocale ".UTF8" + the user's locale,
// Game.cpp:1034, prints "323,5"), so the locale's decimal point is turned back into '.'.
std::string DecimalReal(double v, int precision) {
    if (std::isnan(v)) {
        return "nan";
    }
    if (std::isinf(v)) {
        return v < 0 ? "-inf" : "inf";
    }
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.*g", precision, v);
    const char* dp = std::localeconv()->decimal_point;
    if (dp != nullptr && dp[0] != '\0' && dp[0] != '.') {
        for (char& c : buf) {
            if (c == dp[0]) {
                c = '.';
            }
        }
    }
    return buf;
}

int HexWidth(const std::string& t) {
    if (t == "u8" || t == "s8") {
        return 2;
    }
    if (t == "u16" || t == "s16") {
        return 4;
    }
    if (t == "u32" || t == "s32" || t == "f32") {
        return 8;
    }
    return 16; // u64, f64, and an unknown tag (printed raw)
}

} // namespace

std::string oracle::FormatDumpValue(const std::string& type, uint64_t bits) {
    char hex[24];
    std::snprintf(hex, sizeof hex, "0x%0*llx", HexWidth(type), (unsigned long long) bits);
    std::string dec;
    if (type == "f32") {
        const uint32_t u = (uint32_t) bits;
        float f;
        std::memcpy(&f, &u, sizeof f);
        dec = DecimalReal(f, 9);
    } else if (type == "f64") {
        double d;
        std::memcpy(&d, &bits, sizeof d);
        dec = DecimalReal(d, 17);
    } else if (type == "s8") {
        dec = std::to_string((int) (int8_t) (uint8_t) bits);
    } else if (type == "s16") {
        dec = std::to_string((int) (int16_t) (uint16_t) bits);
    } else if (type == "s32") {
        dec = std::to_string((long long) (int32_t) (uint32_t) bits);
    } else if (type == "u8" || type == "u16" || type == "u32" || type == "u64") {
        dec = std::to_string((unsigned long long) bits);
    } else {
        dec = "?"; // a tag this dump does not know: the bits, never a guessed decimal
    }
    return type + " " + hex + " " + dec;
}

std::string oracle::DumpPathFor(const std::string& hashLogPath, uint32_t iteration) {
    const std::string file = "dump-" + std::to_string(iteration) + ".txt";
    const std::filesystem::path dir = std::filesystem::path(hashLogPath).parent_path();
    return dir.empty() ? file : (dir / file).string();
}

void oracle::DumpSink::field(const std::string& path, const char* type, uint64_t bits) {
    std::fprintf(f_, "%s = %s\n", path.c_str(), FormatDumpValue(type, bits).c_str());
    count++;
}

oracle::DumpFile::~DumpFile() {
    if (f_ != nullptr) {
        std::fclose(f_); // no trailer: an aborted run's dump reads as incomplete (no #fields)
    }
}

bool oracle::DumpFile::open(const std::string& path) {
    if (f_ != nullptr) {
        lastError = "dump already open: " + path_;
        return false;
    }
    f_ = std::fopen(path.c_str(), "w");
    if (f_ == nullptr) {
        lastError = "fopen failed: " + path + ": " + std::strerror(errno);
        return false;
    }
    path_ = path;
    begun_ = false;
    return true;
}

oracle::FieldSink* oracle::DumpFile::begin(uint32_t iteration, const char* mode) {
    if (f_ == nullptr || begun_) {
        return nullptr;
    }
    begun_ = true;
    std::fprintf(f_, "#mk64dump v1 iter=%u mode=%s\n", (unsigned) iteration, mode);
    sink_ = DumpSink(f_);
    return &sink_;
}

bool oracle::DumpFile::finish(const char* hashLine) {
    if (f_ == nullptr || !begun_) {
        lastError = "dump finish without begin";
        return false;
    }
    const size_t n = std::strlen(hashLine);
    std::fprintf(f_, "#fields %zu\n#hashline %s%s", sink_.count, hashLine, (n > 0 && hashLine[n - 1] == '\n') ? "" : "\n");
    return close();
}

bool oracle::DumpFile::notReached(int64_t lastIteration) {
    if (f_ == nullptr) {
        lastError = "dump not open";
        return false;
    }
    if (lastIteration < 0) {
        std::fprintf(f_, "#not-reached last_iteration=none\n");
    } else {
        std::fprintf(f_, "#not-reached last_iteration=%lld\n", (long long) lastIteration);
    }
    return close();
}

bool oracle::DumpFile::close() {
    const bool ok = std::ferror(f_) == 0;
    const bool closed = std::fclose(f_) == 0;
    f_ = nullptr;
    if (!ok || !closed) {
        lastError = "dump write/close failed: " + path_;
        return false;
    }
    return true;
}
