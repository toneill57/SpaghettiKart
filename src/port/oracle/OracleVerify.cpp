// --oracle-verify A B (FASE 1.6.2): replaces 1.3's stub. Std-only (OracleVerify.h); the format is OracleHashLog.h.
#include "OracleVerify.h"
#include "OracleCli.h"
#include "OracleHashLog.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <istream>
#include <ostream>
#include <set>
#include <sstream>

namespace {

// Decimal digits only — no sign, space or prefix — and <= UINT32_MAX. Every character is checked: never a prefix parse that
// ignores its end pointer (the engine library's StringHelper::StrToL).
bool ParseU32(const std::string& t, uint32_t& v) {
    if (t.empty() || t.size() > 10) {
        return false;
    }
    uint64_t x = 0;
    for (char c : t) {
        if (c < '0' || c > '9') {
            return false;
        }
        x = x * 10 + (uint64_t) (c - '0');
    }
    if (x > UINT32_MAX) {
        return false;
    }
    v = (uint32_t) x;
    return true;
}

// Exactly 16 lowercase hex digits, no prefix — what FormatHashLine's "%016llx" writes.
bool ParseHex16(const std::string& t, uint64_t& v) {
    if (t.size() != 16) {
        return false;
    }
    v = 0;
    for (char c : t) {
        int d;
        if (c >= '0' && c <= '9') {
            d = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            d = c - 'a' + 10;
        } else {
            return false;
        }
        v = (v << 4) | (uint64_t) d;
    }
    return true;
}

// Data lines are split on single spaces, so a doubled, leading or trailing space shows up as an empty token.
std::vector<std::string> SplitSpaces(const std::string& s) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t sp = s.find(' ', start);
        out.push_back(s.substr(start, sp == std::string::npos ? std::string::npos : sp - start));
        if (sp == std::string::npos) {
            return out;
        }
        start = sp + 1;
    }
}

std::string Join(const std::vector<std::string>& v) {
    std::string out;
    for (size_t i = 0; i < v.size(); i++) {
        out += (i ? "," : "") + v[i];
    }
    return out;
}

// Informational only (a Release-vs-Debug pair, another replayer): every key present on either side whose values differ or
// that one side lacks ("-"). Never an exit cause.
void PrintMeta(const std::map<std::string, std::string>& a, const std::map<std::string, std::string>& b, std::ostream& out) {
    std::set<std::string> keys;
    for (const auto& kv : a) {
        keys.insert(kv.first);
    }
    for (const auto& kv : b) {
        keys.insert(kv.first);
    }
    for (const std::string& k : keys) {
        const auto ia = a.find(k);
        const auto ib = b.find(k);
        if (ia != a.end() && ib != b.end() && ia->second == ib->second) {
            continue;
        }
        out << "META " << k << " a=" << (ia == a.end() ? std::string("-") : ia->second)
            << " b=" << (ib == b.end() ? std::string("-") : ib->second) << "\n";
    }
}

// The first divergent iteration: the first differing group in `groups=` order (`all` only when nothing else differs — a
// hasher bug, not a simulation difference), and the list of every differing group.
void ReportFirst(const std::vector<std::string>& groups, const oracle::HashLine& a, const oracle::HashLine& b,
                 std::ostream& out) {
    int first = -1;
    int allIdx = -1;
    std::string list;
    for (size_t g = 0; g < groups.size(); g++) {
        if (groups[g] == "all") {
            allIdx = (int) g;
        }
        if (a.values[g] == b.values[g]) {
            continue;
        }
        list += " " + groups[g];
        if (first < 0 && groups[g] != "all") {
            first = (int) g;
        }
    }
    const bool allOnly = first < 0;
    if (allOnly) {
        first = allIdx;
    }
    char buf[160];
    std::snprintf(buf, sizeof buf, "DIVERGE iter=%u group=%s a=0x%016llx b=0x%016llx\n", a.iteration, groups[first].c_str(),
                  (unsigned long long) a.values[first], (unsigned long long) b.values[first]);
    out << buf << "DIVERGE_GROUPS " << a.iteration << list << "\n";
    if (allOnly) {
        out << "NOTE all-only: every component group is equal but 'all' differs - suspect the hasher, not the simulation\n";
    }
}

} // namespace

oracle::HashLogReader::Next oracle::HashLogReader::bad(std::ostream& out, const std::string& why) {
    out << "MALFORMED file=" << name << " line=" << lineNo << " reason=" << why << "\n";
    return Next::Bad;
}

bool oracle::HashLogReader::badHeader(std::ostream& out, size_t line, const std::string& why) {
    out << "MALFORMED file=" << name << " line=" << line << " reason=" << why << "\n";
    return false;
}

bool oracle::HashLogReader::readLine(std::string& s, bool& unterminated) {
    if (!std::getline(in_, s)) {
        return false;
    }
    lineNo++;
    unterminated = in_.eof(); // getline reached EOF before a '\n': the writer was cut off mid-line
    if (!s.empty() && s.back() == '\r') {
        s.pop_back();
    }
    return true;
}

bool oracle::HashLogReader::readHeader(std::ostream& out) {
    std::string s;
    bool cut = false;
    if (!readLine(s, cut)) {
        return badHeader(out, 1, in_.bad() ? "read-error" : "empty");
    }
    if (s != kHashLogMagic) {
        return badHeader(out, lineNo, "bad-header");
    }
    if (cut) {
        return badHeader(out, lineNo, "truncated");
    }
    // Any number of `# key=value …` lines (MK64HASH 1 has carried two, then three: FASE 1.6 D1); `# groups=` is found by
    // its key, never by its line number. A token without '=' is a comment word.
    bool sawGroups = false;
    while (in_.peek() == '#' && readLine(s, cut)) {
        if (cut) {
            return badHeader(out, lineNo, "truncated");
        }
        if (s.size() > kMaxHashLine) {
            return badHeader(out, lineNo, "line-too-long");
        }
        std::istringstream ts(s.substr(1));
        std::string tok;
        while (ts >> tok) {
            const size_t eq = tok.find('=');
            if (eq == std::string::npos || eq == 0) {
                continue;
            }
            const std::string key = tok.substr(0, eq);
            const std::string value = tok.substr(eq + 1);
            if (key != "groups") {
                meta.emplace(key, value);
                continue;
            }
            if (sawGroups) {
                return badHeader(out, lineNo, "bad-groups (a second groups= line)");
            }
            sawGroups = true;
            std::set<std::string> seen;
            size_t start = 0;
            for (;;) {
                const size_t comma = value.find(',', start);
                const std::string g = value.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                if (g.empty() || !seen.insert(g).second) {
                    return badHeader(out, lineNo, "bad-groups (empty or duplicate name)");
                }
                groups.push_back(g);
                if (comma == std::string::npos) {
                    break;
                }
                start = comma + 1;
            }
        }
    }
    if (!sawGroups) {
        return badHeader(out, lineNo + 1, "no-groups-line");
    }
    return true;
}

oracle::HashLogReader::Next oracle::HashLogReader::next(HashLine& line, std::ostream& out) {
    std::string s;
    bool cut = false;
    while (readLine(s, cut)) {
        if (cut) {
            return bad(out, "truncated");
        }
        if (s.size() > kMaxHashLine) {
            return bad(out, "line-too-long");
        }
        if (s.empty() || s[0] == '#') {
            continue;
        }
        uint32_t n = 0;
        if (s.rfind("END ", 0) == 0) {
            if (!ParseU32(s.substr(4), n) || n != dataLines) {
                return bad(out, "end-count");
            }
            std::string rest;
            while (readLine(rest, cut)) {
                if (!rest.empty()) {
                    return bad(out, "data-after-end");
                }
            }
            return Next::End;
        }
        const std::vector<std::string> t = SplitSpaces(s);
        for (const std::string& tok : t) {
            if (tok.empty()) {
                return bad(out, "bad-spacing");
            }
        }
        if (!ParseU32(t[0], n)) {
            return bad(out, "bad-iteration");
        }
        if (n != dataLines) { // 0-based, +1 per line
            return bad(out, "iteration-gap expected=" + std::to_string(dataLines) + " got=" + t[0]);
        }
        line.iteration = n;
        line.values.assign(groups.size(), 0);
        for (size_t g = 0; g < groups.size(); g++) {
            const std::string want = groups[g] + "=";
            if (g + 1 >= t.size() || t[g + 1].compare(0, want.size(), want) != 0) {
                return bad(out, "expected-group " + groups[g]);
            }
            if (!ParseHex16(t[g + 1].substr(want.size()), line.values[g])) {
                return bad(out, "bad-hex " + groups[g]);
            }
        }
        if (t.size() > groups.size() + 1) {
            return bad(out, "extra-token");
        }
        dataLines++;
        return Next::Line;
    }
    return bad(out, in_.bad() ? "read-error" : "truncated no-END");
}

int oracle::VerifyStreams(std::istream& a, const std::string& nameA, std::istream& b, const std::string& nameB,
                          std::ostream& out) {
    using N = HashLogReader::Next;
    HashLogReader ra(a, nameA);
    HashLogReader rb(b, nameB);
    const bool ha = ra.readHeader(out);
    const bool hb = rb.readHeader(out); // both read: two bad headers are both reported
    if (!ha || !hb) {
        return kVerifyInvalid;
    }
    if (ra.groups != rb.groups) {
        out << "GROUPS a=" << Join(ra.groups) << " b=" << Join(rb.groups) << "\n";
        return kVerifyInvalid;
    }
    PrintMeta(ra.meta, rb.meta, out);
    bool invalid = false;
    bool diverged = false;
    size_t common = 0;
    HashLine la;
    HashLine lb;
    for (;;) {
        const N xa = ra.next(la, out);
        const N xb = rb.next(lb, out);
        if (xa == N::Bad || xb == N::Bad) {
            invalid = true;
            break;
        }
        if (xa == N::End && xb == N::End) {
            break;
        }
        if (xa == N::End || xb == N::End) {
            // One log ended first: the other's tail is still validated, then both lengths are reported. A broken tail is
            // reported as such, never as a length.
            HashLogReader& longer = (xa == N::End) ? rb : ra;
            HashLine tail;
            N x;
            while ((x = longer.next(tail, out)) == N::Line) {
            }
            if (x == N::Bad) {
                invalid = true;
                break;
            }
            out << "LENGTH a=" << ra.dataLines << " b=" << rb.dataLines
                << " last_common_iter=" << (common ? std::to_string(common - 1) : std::string("none")) << "\n";
            // D2: after a divergence inside the common prefix, a different length is its consequence (the run ended
            // elsewhere) — information, the exit stays 1. Over an identical prefix it is structural: exit 2.
            if (!diverged) {
                invalid = true;
            }
            break;
        }
        common++; // both readers enforce 0-based contiguous iterations ⇒ la.iteration == lb.iteration
        if (!diverged && la.values != lb.values) {
            diverged = true;
            ReportFirst(ra.groups, la, lb, out);
        }
    }
    if (!invalid && common == 0) {
        out << "MALFORMED file=" << nameA << " reason=no-data\nMALFORMED file=" << nameB << " reason=no-data\n";
        invalid = true;
    }
    if (invalid) {
        return kVerifyInvalid; // 2 wins: a DIVERGE already printed stays as the diagnosis of the valid prefix
    }
    if (diverged) {
        return kVerifyDiverge;
    }
    out << "IDENTICAL iters=" << common << "\n";
    return kVerifyIdentical;
}

int oracle::VerifyFiles(const char* pathA, const char* pathB, std::ostream& out) {
    std::error_code ec;
    if (std::filesystem::equivalent(pathA, pathB, ec)) {
        out << "MALFORMED file=" << pathB << " reason=same-file (" << pathA << ")\n";
        return kVerifyInvalid;
    }
    for (const char* p : { pathA, pathB }) {
        std::error_code dirEc;
        if (std::filesystem::is_directory(p, dirEc)) {
            out << "MALFORMED file=" << p << " reason=cannot-open (is a directory)\n";
            return kVerifyInvalid;
        }
        errno = 0;
        if (!std::ifstream(p, std::ios::binary)) { // errno is best effort on libc++ / UCRT: the path is what matters
            out << "MALFORMED file=" << p << " reason=cannot-open (" << (errno != 0 ? std::strerror(errno) : "open failed")
                << ")\n";
            return kVerifyInvalid;
        }
    }
    std::ifstream a(pathA, std::ios::binary);
    std::ifstream b(pathB, std::ios::binary);
    return VerifyStreams(a, pathA, b, pathB, out);
}

extern "C" int Oracle_Verify(const char* pathA, const char* pathB) {
    std::ostringstream out;
    const int rc = oracle::VerifyFiles(pathA, pathB, out);
    std::fputs(out.str().c_str(), stdout); // main flushes stdout before _Exit (Game.cpp)
    return rc;
}
