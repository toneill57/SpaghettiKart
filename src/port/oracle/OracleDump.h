#pragma once
// --oracle-dump-at N (FASE 1.6.4): every field of the walk that writes hash line N (oracle::HashState with a sink — never a
// second enumeration), one per line:
//   #mk64dump v1 iter=N mode=record|replay
//   players.gPlayers[1].pos[0] = f32 0x43a1c000 323.5          (path = <type> 0x<bits> <decimal>)
//   …
//   #fields <count>
//   #hashline <the log's line N, byte for byte>                  (ties the dump to its run)
// or, when the run never reached N, the single trailer `#not-reached last_iteration=M|none`.
// Std-only: compiled into the game and into oracle_tests.
#include "OracleHash.h"

#include <cstdint>
#include <cstdio>
#include <string>

namespace oracle {

// "<type> 0x<bits, the type's width> <decimal>": f32 %.9g and f64 %.17g (both round-trip), always with '.', NaN / inf
// canonical (the hex keeps sign and payload); signed tags sign-extended from their own width (the walk zero-extends them).
std::string FormatDumpValue(const std::string& type, uint64_t bits);

// <directory of the hash log>/dump-N.txt; just dump-N.txt when the log path has no directory part.
std::string DumpPathFor(const std::string& hashLogPath, uint32_t iteration);

class DumpSink final : public FieldSink {
  public:
    explicit DumpSink(std::FILE* f) : f_(f) {
    }
    void field(const std::string& path, const char* type, uint64_t bits) override;
    size_t count = 0;

  private:
    std::FILE* f_;
};

// The dump file: opened with the hash log (so an unwritable directory fails at iteration 0, not after a long run), written
// once, closed by finish() or notReached().
class DumpFile {
  public:
    DumpFile() = default;
    DumpFile(const DumpFile&) = delete;
    DumpFile& operator=(const DumpFile&) = delete;
    ~DumpFile();

    bool open(const std::string& path);                   // false + lastError (with the path)
    bool isOpen() const {
        return f_ != nullptr;
    }
    FieldSink* begin(uint32_t iteration, const char* mode); // writes the header; nullptr unless open and not yet begun
    bool finish(const char* hashLine);                      // `#fields` + `#hashline`, close; false if not begun or on error
    bool notReached(int64_t lastIteration);                 // `#not-reached last_iteration=…` (-1 = none), close
    std::string lastError;

  private:
    bool close();
    std::FILE* f_ = nullptr;
    DumpSink sink_{ nullptr };
    bool begun_ = false;
    std::string path_;
};

} // namespace oracle
