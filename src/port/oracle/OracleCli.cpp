#include "OracleCli.h"
#include "OracleRecording.h"
#include "OracleSetupRace.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

// Strict unsigned parse: the whole string, no sign, <= max. base 0 = strtoul's decimal / 0x hex / 0 octal; base 10 = decimal.
bool ParseUnsigned(const char* s, int base, unsigned long max, unsigned long& out) {
    if (s == nullptr || *s == '\0' || *s == '-' || *s == '+') {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long v = std::strtoul(s, &end, base);
    if (errno != 0 || end == s || *end != '\0' || v > max) {
        return false;
    }
    out = v;
    return true;
}

// FASE 1.6 D5: canonical decimal only — digits, no sign, no space, no leading zero (0 itself excepted), <= max. Unlike
// ParseUnsigned's base 0, `0x11` and `017` are refused rather than read as 17 and 15.
bool ParseDecimal(const char* s, unsigned long max, unsigned long& out) {
    if (s == nullptr || *s == '\0' || (s[0] == '0' && s[1] != '\0')) {
        return false;
    }
    unsigned long long v = 0;
    for (const char* p = s; *p != '\0'; p++) {
        if (*p < '0' || *p > '9' || p - s >= 10) {
            return false;
        }
        v = v * 10 + (unsigned long long) (*p - '0');
    }
    if (v > max) {
        return false;
    }
    out = (unsigned long) v;
    return true;
}

int Usage(const std::string& message) {
    std::fprintf(stderr, "oracle: %s\n", message.c_str());
    return 2;
}

} // namespace

int Oracle_ParseArgsInto(int argc, char** argv, OracleConfig& cfg) {
    // No-window modes run only after the WHOLE command line is valid.
    const char* infoPath = nullptr;
    const char* verifyA = nullptr;
    const char* verifyB = nullptr;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a.rfind("--oracle", 0) != 0) {
            continue; // not ours (e.g. macOS passes -psn_… on a Finder launch)
        }
        const char* value = nullptr;
        auto need = [&]() -> bool { // a flag is never another flag's value
            if (i + 1 >= argc || std::string(argv[i + 1]).rfind("--oracle", 0) == 0) {
                return false;
            }
            value = argv[++i];
            return true;
        };
        unsigned long n = 0;
        if (a == "--oracle-record" || a == "--oracle-replay") {
            if (!need()) {
                return Usage(a + " needs a value");
            }
            if (cfg.mode != OracleMode::Off) {
                return Usage(a + ": only one of --oracle-record / --oracle-replay");
            }
            cfg.mode = (a == "--oracle-record") ? OracleMode::Record : OracleMode::Replay;
            (cfg.mode == OracleMode::Record ? cfg.recordPath : cfg.replayPath) = value;
        } else if (a == "--oracle-hash-log") {
            if (!need()) {
                return Usage(a + " needs a value");
            }
            cfg.hashLogPath = value;
        } else if (a == "--oracle-seed") {
            if (!need() || !ParseUnsigned(value, 0, 0xFFFF, n)) {
                return Usage(a + " needs a value in 0..0xFFFF");
            }
            cfg.seed = (uint16_t) n;
            cfg.seedSetOnCli = true;
        } else if (a == "--oracle-seed-override") { // FASE 1.7 negative control (replay only, checked below)
            if (!need() || !ParseUnsigned(value, 0, 0xFFFF, n)) {
                return Usage(a + " needs a value in 0..0xFFFF");
            }
            cfg.seedOverride = (int32_t) n;
        } else if (a == "--oracle-no-seed-write") { // FASE 1.7, record only: keeps F1 studiable unmasked (1.6b)
            cfg.noSeedWrite = true;
        } else if (a == "--oracle-exit-at-end") {
            cfg.exitAtEnd = true;
        } else if (a == "--oracle-accept-compiler") { // FASE 1.6b L6 (replay only, checked below)
            // The value is the recorded compiler text, taken as it is. Longer than the header field, it can equal no
            // recording's value.
            const size_t fieldBytes = sizeof(oracle::Header::compiler);
            if (!need() || *value == '\0' || std::string(value).size() > fieldBytes) {
                return Usage(a + " needs the recording's compiler text (1.." + std::to_string(fieldBytes) +
                             " bytes; --oracle-info prints it)");
            }
            cfg.acceptCompiler = value;
        } else if (a == "--oracle-dump-at") {
            if (!need() || !ParseDecimal(value, 0x7FFFFFFF, n)) {
                return Usage(a + " needs a decimal iteration in 0..2147483647");
            }
            cfg.dumpAtIteration = (int32_t) n;
        } else if (a == "--oracle-probe-tick-at") {
            // Decimal, >= 1: iteration 0 is the startup read (main.c thread5_game_loop), which no guard call precedes.
            if (!need() || !ParseUnsigned(value, 10, 0x7FFFFFFF, n) || n == 0) {
                return Usage(a + " needs a decimal iteration >= 1");
            }
            cfg.probeTickAt = (int32_t) n;
        } else if (a == "--oracle-probe-straddle") { // FASE 1.4.5 probe 1
            cfg.probeStraddle = true;
        } else if (a == "--oracle-probe-audio-serial") {
            cfg.probeAudioSerial = true;
        } else if (a == "--oracle-probe-audio-concurrent") { // FASE 1.6b: the order before the fix (A/B control)
            cfg.probeAudioConcurrent = true;
        } else if (a == "--oracle-probe-selftest") {
            cfg.probeSelftest = true;
        } else if (a == "--oracle-info") { // no window
            if (!need()) {
                return Usage(a + " needs a value");
            }
            infoPath = value;
        } else if (a == "--oracle-verify") { // no window (FASE 1.6, OracleVerify.cpp)
            const char* x = nullptr;
            if (!need()) {
                return Usage(a + " needs two files");
            }
            x = value;
            if (!need()) {
                return Usage(a + " needs two files");
            }
            verifyA = x;
            verifyB = value;
        } else {
            return Usage("unknown flag " + a);
        }
    }
    const int noWindowModes = (infoPath != nullptr ? 1 : 0) + (verifyA != nullptr ? 1 : 0);
    const bool anyProbe = cfg.probeTickAt >= 0 || cfg.probeStraddle || cfg.probeAudioSerial || cfg.probeAudioConcurrent ||
                          cfg.probeSelftest;
    const bool dumpAt = cfg.dumpAtIteration >= 0;
    const bool seedFlags = cfg.seedSetOnCli || cfg.seedOverride >= 0 || cfg.noSeedWrite;
    const bool acceptFlag = !cfg.acceptCompiler.empty();
    if (noWindowModes > 1 ||
        (noWindowModes == 1 && (cfg.mode != OracleMode::Off || anyProbe || dumpAt || seedFlags || acceptFlag))) {
        return Usage("--oracle-info / --oracle-verify run alone (no window, no --oracle-record / --oracle-replay, no probe, "
                     "no --oracle-dump-at, no seed flag, no --oracle-accept-compiler)");
    }
    if (infoPath != nullptr) {
        return Oracle_PrintInfo(infoPath);
    }
    if (verifyA != nullptr) {
        return Oracle_Verify(verifyA, verifyB);
    }
    if (dumpAt && cfg.mode == OracleMode::Off) {
        return Usage("--oracle-dump-at needs --oracle-record or --oracle-replay (it dumps a running session)");
    }
    if (cfg.probeTickAt >= 0 && cfg.mode != OracleMode::Replay) {
        return Usage("--oracle-probe-tick-at is refused unless --oracle-replay (never in a recording)");
    }
    if ((cfg.probeStraddle || cfg.probeAudioSerial || cfg.probeAudioConcurrent || cfg.probeSelftest) &&
        cfg.mode == OracleMode::Off) {
        return Usage("--oracle-probe-straddle / -audio-serial / -audio-concurrent / -selftest need --oracle-record or "
                     "--oracle-replay");
    }
    if (cfg.probeAudioSerial && cfg.probeAudioConcurrent) { // FASE 1.6b: two orders of the audio frame at once
        return Usage("--oracle-probe-audio-serial and --oracle-probe-audio-concurrent contradict each other");
    }
    if (cfg.probeSelftest && cfg.mode == OracleMode::Record) {
        return Usage("--oracle-probe-selftest is refused in a recording (it writes gRandomSeed16, even if it restores it)");
    }
    if (cfg.probeSelftest && !cfg.probeStraddle) {
        return Usage("--oracle-probe-selftest is the control of --oracle-probe-straddle: pass both");
    }
    // FASE 1.7: a seed flag in the wrong mode would silently do nothing.
    if (cfg.seedOverride >= 0 && cfg.mode != OracleMode::Replay) {
        return Usage("--oracle-seed-override is replay-only");
    }
    if (cfg.seedSetOnCli && cfg.mode != OracleMode::Record) {
        return Usage("--oracle-seed needs --oracle-record (a replay writes the recording's header seed; its control is "
                     "--oracle-seed-override)");
    }
    if (cfg.noSeedWrite && cfg.mode != OracleMode::Record) {
        return Usage("--oracle-no-seed-write is record-only (a recording made with it has no SETUP_RACE event and replays "
                     "as legacy)");
    }
    if (cfg.noSeedWrite && cfg.seedSetOnCli) {
        return Usage("--oracle-no-seed-write and --oracle-seed contradict each other");
    }
    // FASE 1.6b L6: in a recording, or with the oracle off, the flag would silently do nothing.
    if (acceptFlag && cfg.mode != OracleMode::Replay) {
        return Usage("--oracle-accept-compiler is replay-only (it names the compiler of the recording being replayed)");
    }
    if (cfg.mode != OracleMode::Off && cfg.hashLogPath.empty()) {
        cfg.hashLogPath = (cfg.mode == OracleMode::Record ? cfg.recordPath : cfg.replayPath) + ".mk64hash";
        cfg.hashLogDefaulted = true; // FASE 1.5: a replay refuses this path if it already exists (the recording's log)
    }
    return -1;
}

int Oracle_ParseArgs(int argc, char** argv) {
    return Oracle_ParseArgsInto(argc, argv, Oracle_Config());
}

int Oracle_PrintInfo(const char* path) {
    oracle::Recording r;
    std::string err;
    if (!oracle::read(path, r, err)) {
        std::fprintf(stderr, "oracle: --oracle-info %s: %s\n", path, err.c_str());
        return 2;
    }
    const oracle::Header& h = r.header;
    using ull = unsigned long long;
    std::printf("version=%u\nheaderBytes=%u\n", h.version, h.headerBytes);
    std::printf("buildVersion=%.*s\ncompiler=%.*s\n", (int) sizeof h.buildVersion, h.buildVersion, (int) sizeof h.compiler,
                h.compiler);
    std::printf("buildType=%.*s\nplatform=%.*s\n", (int) sizeof h.buildType, h.buildType, (int) sizeof h.platform,
                h.platform);
    std::printf("binaryHash=0x%016llx\ngameArchiveHash=0x%016llx\nportArchiveHash=0x%016llx\n", (ull) h.binaryHash,
                (ull) h.gameArchiveHash, (ull) h.portArchiveHash);
    std::printf("modListHash=0x%016llx\nconfigHash=0x%016llx\nfpWord=0x%016llx\n", (ull) h.modListHash,
                (ull) h.configHash, (ull) h.fpWord);
    std::printf("tickLogic=%d\nskipIntro=%d\nseed=0x%04x\n", h.tickLogic, h.skipIntro, (unsigned) h.seed);
    std::printf("pads=%zu\nevents=%zu\ncleanEnd=%s\n", r.pads.size(), r.events.size(), r.cleanEnd ? "true" : "false");
    std::fputs(oracle::FormatSetupRaceInfo(r).c_str(), stdout); // FASE 1.7: replaySeedWrite= + one line per SETUP_RACE
    return 0;
}
