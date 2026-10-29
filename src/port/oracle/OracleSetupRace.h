#pragma once
// The seed write at setup_race (FASE 1.7): the decision, std-only. Compiled into the game and into oracle_tests; the thin
// wrapper that reads and writes the game globals is Oracle_OnSetupRace (Oracle.cpp), called by src/main.c `case RACING:`
// on the line before setup_race().
#include <cstdint>
#include <string>
#include <vector>

#include "OracleRecording.h" // Recording, kRecSetupRace
#include "OracleState.h"     // OracleMode

namespace oracle {

// random_u16 resets 22026 to 0 before stepping (src/racing/math_util.c:1013-1015), so seeds 0 and 22026 give one stream.
constexpr uint16_t kSeedAliasOfZero = 22026;
// …and 0x06fd and 0x54aa both output 0 (the second class, found by enumeration in the 1.7 review): one stream too.
constexpr uint16_t kSeedAlias06fd = 0x06FD;
constexpr uint16_t kSeedAlias54aa = 0x54AA;

struct SetupRaceInput {
    OracleMode mode = OracleMode::Off;
    uint32_t iteration = 0;  // the index the PADS record of THIS thread5_iteration will carry (1.3 sIteration, used as is)
    uint32_t ordinal = 0;    // 0-based count of setup_race() calls seen so far in this process
    uint16_t recordSeed = 0; // OracleConfig::seed (record; equals the header seed 1.3 wrote)
    uint16_t headerSeed = 0; // the loaded recording's header.seed (replay)
    int32_t seedOverride = -1; // -1 = none, else 0..0xFFFF (replay only: the negative control)
    const std::vector<uint32_t>* recordedIterations = nullptr; // SETUP_RACE iterations, file order (replay)
    bool pastEndOfRecording = false; // replay consumed the last PADS record and is on live pads
    bool seedWriteOff = false;       // record: --oracle-no-seed-write (the recording then replays as legacy)
};

struct SetupRaceDecision {
    bool writeSeed = false;
    uint16_t seed = 0;
    bool appendEvent = false; // record only
    // Replay of a recording with NO SETUP_RACE event (every recording before FASE 1.7, or --oracle-no-seed-write): no check,
    // no write — it replays exactly as it was recorded (Tarek's decision 2026-10-28, quoted in implement/fase-1.md §1.7).
    bool legacy = false;
    bool fatal = false;
    std::string reason;
};

// a and b give one random_u16 stream: equal, or in one alias class (the state after a call IS its output, so seeds with
// one first output never part). Enumerated over all 65536 seeds (test_seed_alias_classes): exactly {0, 22026} and
// {0x06fd, 0x54aa}.
bool StreamEquivalent(uint16_t a, uint16_t b);
SetupRaceDecision DecideSetupRace(const SetupRaceInput& in);

// Replay, at the hook of `iteration`: no recorded PADS is left for it. True from iteration N = recordedPads on, BEFORE the
// pads read of N sets `live` (the hook runs before read_controllers()).
bool ReplayIterationPastEnd(uint32_t iteration, size_t recordedPads, bool live);

// Replay, at load: why --oracle-seed-override cannot be a control on this recording ("" = it can). A legacy recording
// (0 events) wrote nothing to contradict; a stream-equivalent value cannot differ. seedOverride -1 = none.
std::string SeedOverrideProblem(size_t setupRaceEvents, uint16_t headerSeed, int32_t seedOverride);

// The SETUP_RACE event iterations of a recording, in file order.
std::vector<uint32_t> SetupRaceIterations(const Recording& r);

// --oracle-info's tail: `replaySeedWrite=legacy|header`, then one `setup_race #k iter=N` line per event.
std::string FormatSetupRaceInfo(const Recording& r);

} // namespace oracle
