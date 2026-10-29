#include "OracleSetupRace.h"

#include <cstdio>

bool oracle::StreamEquivalent(uint16_t a, uint16_t b) {
    // The two alias classes of random_u16 (math_util.c:1010-1036), each mapped to its smaller member:
    // 22026 is reset to 0 before the step (:1013-1015), so both output 0xe074;
    // 0x54aa reaches temp2 == 43605, which collapses to 0 (:1025-1027), and 0x06fd outputs temp2 ^ 0x8180 = 0 (:1031-1032).
    auto canon = [](uint16_t s) {
        return s == kSeedAliasOfZero ? (uint16_t) 0 : s == kSeedAlias54aa ? kSeedAlias06fd : s;
    };
    return canon(a) == canon(b);
}

bool oracle::ReplayIterationPastEnd(uint32_t iteration, size_t recordedPads, bool live) {
    return live || (size_t) iteration >= recordedPads;
}

std::string oracle::SeedOverrideProblem(size_t setupRaceEvents, uint16_t headerSeed, int32_t seedOverride) {
    if (seedOverride < 0) {
        return "";
    }
    char buf[200];
    if (setupRaceEvents == 0) {
        std::snprintf(buf, sizeof buf,
                      "--oracle-seed-override 0x%04x on a legacy recording (no SETUP_RACE event): nothing was written at "
                      "record time, so the negative control would prove nothing",
                      (unsigned) seedOverride);
        return buf;
    }
    if (StreamEquivalent((uint16_t) seedOverride, headerSeed)) {
        std::snprintf(buf, sizeof buf,
                      "--oracle-seed-override 0x%04x is stream-equivalent to header seed 0x%04x: the negative control "
                      "would prove nothing",
                      (unsigned) seedOverride, (unsigned) headerSeed);
        return buf;
    }
    return "";
}

// A fatal decision writes nothing: the wrapper aborts the run (exit 4) with `reason`.
oracle::SetupRaceDecision oracle::DecideSetupRace(const SetupRaceInput& in) {
    SetupRaceDecision d;
    char buf[200];
    if (in.mode == OracleMode::Off) {
        return d;
    }
    if (in.mode == OracleMode::Record) {
        if (!in.seedWriteOff) {
            d.writeSeed = true;
            d.seed = in.recordSeed;
            d.appendEvent = true;
        }
        return d;
    }
    // Replay.
    const size_t n = in.recordedIterations != nullptr ? in.recordedIterations->size() : 0;
    if (n == 0) {
        if (in.seedOverride >= 0) {
            std::snprintf(buf, sizeof buf,
                          "seed override 0x%04x on a legacy recording (no SETUP_RACE event): nothing was written at record "
                          "time, so the negative control would prove nothing",
                          (unsigned) in.seedOverride);
            d.fatal = true;
            d.reason = buf;
            return d;
        }
        d.legacy = true;
        return d;
    }
    if (in.seedOverride >= 0 && StreamEquivalent((uint16_t) in.seedOverride, in.headerSeed)) {
        std::snprintf(buf, sizeof buf,
                      "seed override 0x%04x is stream-equivalent to header seed 0x%04x: the negative control would prove "
                      "nothing",
                      (unsigned) in.seedOverride, (unsigned) in.headerSeed);
        d.fatal = true;
        d.reason = buf;
        return d;
    }
    if (!in.pastEndOfRecording) {
        if (in.ordinal >= n) {
            std::snprintf(buf, sizeof buf, "setup_race #%u at replay iteration %u has no SETUP_RACE event (recording has %zu)",
                          in.ordinal, in.iteration, n);
            d.fatal = true;
            d.reason = buf;
            return d;
        }
        const uint32_t want = (*in.recordedIterations)[in.ordinal];
        if (want != in.iteration) {
            std::snprintf(buf, sizeof buf, "SETUP_RACE #%u mismatch: recording iteration=%u, replay iteration=%u", in.ordinal,
                          want, in.iteration);
            d.fatal = true;
            d.reason = buf;
            return d;
        }
    }
    d.writeSeed = true;
    d.seed = in.seedOverride >= 0 ? (uint16_t) in.seedOverride : in.headerSeed;
    return d;
}

std::vector<uint32_t> oracle::SetupRaceIterations(const Recording& r) {
    std::vector<uint32_t> out;
    for (const EventRecord& e : r.events) {
        if (e.type == kRecSetupRace) {
            out.push_back(e.iteration);
        }
    }
    return out;
}

std::string oracle::FormatSetupRaceInfo(const Recording& r) {
    const std::vector<uint32_t> its = SetupRaceIterations(r);
    std::string s = its.empty() ? "replaySeedWrite=legacy\n" : "replaySeedWrite=header\n";
    char buf[64];
    for (size_t k = 0; k < its.size(); k++) {
        std::snprintf(buf, sizeof buf, "setup_race #%zu iter=%u\n", k, its[k]);
        s += buf;
    }
    return s;
}
