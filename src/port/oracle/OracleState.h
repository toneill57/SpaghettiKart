#pragma once
// C++-internal oracle state (FASE 1.2, extended in 1.3 and 1.4). Game C code includes Oracle.h only.
#include <cstdint>
#include <string>

#include "OracleHash.h" // GroupHashes (std-only)

enum class OracleMode : uint8_t { Off = 0, Record = 1, Replay = 2 };

struct OracleConfig {
    OracleMode mode = OracleMode::Off;
    std::string recordPath;  // --oracle-record <path>
    std::string replayPath;  // --oracle-replay <path>
    std::string hashLogPath; // --oracle-hash-log <path>; defaults to <record|replay path>.mk64hash
    bool hashLogDefaulted = false; // FASE 1.5: no --oracle-hash-log given (a replay refuses an existing default)
    uint16_t seed = 0x1234;  // --oracle-seed N  (FASE 1.7: written to gRandomSeed16 before every setup_race, record only)
    bool seedSetOnCli = false;  // --oracle-seed was given (a replay refuses it: it writes the header's seed)
    int32_t seedOverride = -1;  // --oracle-seed-override N (replay only; FASE 1.7 negative control), -1 = none
    bool noSeedWrite = false;   // --oracle-no-seed-write (record only): no write, no SETUP_RACE event ⇒ replays as legacy
    bool exitAtEnd = false;
    // FASE 1.6b L6: --oracle-accept-compiler "<recorded compiler>" (replay only). "" = no flag: the refusal on `compiler`
    // stands. With it, a recording whose compiler is exactly this text replays on another compiler (OracleReplay.h).
    std::string acceptCompiler;
    int32_t dumpAtIteration = -1; // --oracle-dump-at N (FASE 1.6)
    int32_t probeTickAt = -1;     // --oracle-probe-tick-at N: inject gTickLogic = 3 at iteration N (replay only)
    // FASE 1.4.5 probe 1 (audio thread vs. simulation state, T3 P9/N9):
    bool probeStraddle = false;    // --oracle-probe-straddle: re-hash at the end of push_frame, log each group that changed
    bool probeAudioSerial = false; // --oracle-probe-audio-serial: run the audio frame BEFORE the iteration (no overlap)
    // FASE 1.6b: the order before the fix of FINDING 1.5-F1 (the frame overlaps the iteration). The A/B control only.
    bool probeAudioConcurrent = false; // --oracle-probe-audio-concurrent (OracleAudioOrder.h; refused with -audio-serial)
    bool probeSelftest = false;    // --oracle-probe-selftest: flip gRandomSeed16 for the re-hash (control; never recording)
};

// Process-wide singleton (OracleState.cpp, std-only), set by Oracle_ParseArgs (OracleCli.cpp).
OracleConfig& Oracle_Config();

// Fatal oracle failure (Oracle.cpp): logs CRITICAL, flushes the log, the partial recording (no kRecEnd) and the partial hash
// log (no END), exits 4.
[[noreturn]] void Oracle_Abort(const char* reason);

// Clean shutdown (Oracle.cpp): closes the recording with kRecEnd and the hash log with `END n`. Idempotent. Called before
// GameEngine::Instance->Destroy(). false = the recording or the hash log could not be completed (main then exits 4 after
// Destroy(), so the user's config is still saved).
bool Oracle_Shutdown();

// FASE 1.4.5 probe 1 (Oracle.cpp). AtIterationEnd keeps the iteration's hashes; AfterAudio (the last call of push_frame,
// after the wait for the audio frame where the schedule has one there) re-hashes and logs `oracle: STRADDLE iter=N group=G`
// for every group that changed. No-ops unless --oracle-probe-straddle. Since FASE 1.6b the audio thread is idle in that
// window unless --oracle-probe-audio-concurrent (OracleAudioOrder.h).
void Oracle_ProbeAtIterationEnd(uint32_t iteration, const oracle::GroupHashes& g);
void Oracle_ProbeAfterAudio();

// FASE 1.5 replay (Oracle.cpp), for FASE 1.7. C++ only — never in the C header Oracle.h.
namespace oracle {
struct Recording;
}
const oracle::Recording* Oracle_ReplayRecording(); // nullptr unless --oracle-replay; loads (and checks) on first use
bool Oracle_ReplayPastEnd(); // true once the recording is exhausted and live pads are fed (no --oracle-exit-at-end)
