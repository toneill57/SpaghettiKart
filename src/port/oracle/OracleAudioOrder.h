#pragma once
// FASE 1.6b (FINDING 1.5-F1) — the order of the main thread's audio interface and the audio frame. Std-only.
//
// The cause of F1: the main thread's audio interface (func_800CB2C4: the poll of the music script's ports and the post of
// the command message) ran while the audio thread ran its frame, with no fixed order. Which side won decided on which
// iteration the game saw a music cue, and the attract demo forked on it (iteration 1058, sometimes 1067).
//
// push_frame (Game.cpp) and thread5_iteration (main.c) follow the AudioFramePlan of the schedule in force. They hold no
// order of their own: tests/oracle/oracle_tests.cpp checks the plan here and the text of those two functions.
#include <cstdint>

namespace oracle {

enum class AudioSchedule : uint8_t {
    // The fix, in every mode (D1 "always"): the interface, then one whole audio frame, then the rest of the iteration.
    // Nothing overlaps; the commands of iteration K run in audio frame K, as in the majority branch before the fix.
    AfterInterface = 0,
    // --oracle-probe-audio-serial (FASE 1.4.5 probe 1, unchanged): one whole audio frame, then the iteration. Nothing
    // overlaps; the commands of iteration K run in audio frame K+1.
    Serial = 1,
    // --oracle-probe-audio-concurrent: the order before the fix. The frame starts, the iteration overlaps it, the frame is
    // awaited after the iteration. Kept as the A/B control: it is what makes F1 reproducible on a fixed binary.
    Concurrent = 2,
};

// Where the audio frame starts and where the main thread waits for it, relative to thread5_iteration().
struct AudioFramePlan {
    bool startBeforeIteration;     // push_frame, before thread5_iteration()
    bool endBeforeIteration;       // push_frame, before thread5_iteration()
    bool wholeFrameAfterInterface; // thread5_iteration, right after func_800CB2C4(): start and wait
    bool endAfterIteration;        // push_frame, after thread5_iteration()
};

// With no probe flag the schedule is the fix: it is not a choice. The command line refuses both flags together
// (OracleCli.cpp); if both ever reached here, the order that does not overlap wins.
constexpr AudioSchedule AudioScheduleFor(bool probeSerial, bool probeConcurrent) {
    return probeSerial ? AudioSchedule::Serial
                       : probeConcurrent ? AudioSchedule::Concurrent : AudioSchedule::AfterInterface;
}

constexpr AudioFramePlan PlanAudioFrame(AudioSchedule s) {
    switch (s) {
        case AudioSchedule::Serial:
            return { true, true, false, false };
        case AudioSchedule::Concurrent:
            return { true, false, false, true };
        case AudioSchedule::AfterInterface:
            break;
    }
    return { false, false, true, false };
}

// True if the audio thread runs its frame while the main thread runs the iteration.
constexpr bool AudioFrameOverlapsIteration(const AudioFramePlan& p) {
    return p.startBeforeIteration && !p.endBeforeIteration;
}

constexpr const char* AudioScheduleName(AudioSchedule s) {
    switch (s) {
        case AudioSchedule::Serial:
            return "serial";
        case AudioSchedule::Concurrent:
            return "concurrent";
        case AudioSchedule::AfterInterface:
            break;
    }
    return "after-interface";
}

} // namespace oracle
