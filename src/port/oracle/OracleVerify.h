#pragma once
// --oracle-verify A B (FASE 1.6): reads two `.mk64hash` v1 logs (OracleHashLog.h) and reports the FIRST divergent iteration.
// Std-only: compiled into the game and into oracle_tests. No engine or logger header: it runs before GameEngine::Create().
//
// Output (one report per run, then the exit code; precedence 2 > 1 > 0):
//   IDENTICAL iters=N                                             0
//   DIVERGE iter=N group=G a=0x… b=0x…                            1  (G = first differing group in `groups=` order;
//   DIVERGE_GROUPS N <every differing group>                         `all` only when nothing else differs, + NOTE all-only)
//   META <key> a=<v|-> b=<v|->                                    informational, before the verdict (union of keys)
//   LENGTH a=<n> b=<m> last_common_iter=<k|none>                  2, or information after a DIVERGE in the common prefix
//   GROUPS a=<list> b=<list>                                      2
//   MALFORMED file=<path> [line=<n>] reason=<why>                 2
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace oracle {

constexpr int kVerifyIdentical = 0, kVerifyDiverge = 1, kVerifyInvalid = 2;
constexpr size_t kMaxHashLine = 4096; // a data line is < 340 bytes (OracleHashLog.h); a binary file never fits

struct HashLine {
    uint32_t iteration = 0;
    std::vector<uint64_t> values; // one per group of `groups=`, `all` included, in that order
};

// Streams one log: the header once, then one data line per next(). Never holds more than one line.
class HashLogReader {
  public:
    enum class Next { Line, End, Bad };
    HashLogReader(std::istream& in, std::string name) : name(std::move(name)), in_(in) {
    }
    bool readHeader(std::ostream& out);            // `MK64HASH 1`, `# key=value …` lines, one `# groups=`; false ⇒ MALFORMED printed
    Next next(HashLine& line, std::ostream& out); // a data line; End after a valid `END n`; Bad ⇒ MALFORMED printed

    std::vector<std::string> groups;
    std::map<std::string, std::string> meta; // every `key=value` of the `#` lines except `groups`; first occurrence wins
    std::string name;
    size_t lineNo = 0;    // lines read so far (1-based number of the last one)
    size_t dataLines = 0; // data lines accepted so far

  private:
    Next bad(std::ostream& out, const std::string& why);
    bool badHeader(std::ostream& out, size_t line, const std::string& why);
    bool readLine(std::string& s, bool& unterminated); // getline + lineNo + trailing '\r' stripped
    std::istream& in_;
};

int VerifyStreams(std::istream& a, const std::string& nameA, std::istream& b, const std::string& nameB, std::ostream& out);

// Opens both files (binary: '\r' handling is ours on every OS) and runs VerifyStreams; same-file and cannot-open are 2.
int VerifyFiles(const char* pathA, const char* pathB, std::ostream& out);

} // namespace oracle

extern "C" int Oracle_Verify(const char* pathA, const char* pathB); // VerifyFiles to stdout; 0 / 1 / 2 (OracleCli.h)
