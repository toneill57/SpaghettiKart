// tests/oracle/oracle_tests.cpp — checks that survive NDEBUG (the Release tree defines it). `assert` is FORBIDDEN in tests/oracle.
#include <algorithm>
#include <cctype>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <string>
#include <set>
#include <sstream>
#include <utility>
#include <vector>
#include "port/oracle/OracleGuards.h" // later sub-phases add their std-only headers here, always as "port/oracle/…"
#include "port/oracle/OracleHash.h"
#include "port/oracle/OracleRecording.h"
#include "port/oracle/OracleCli.h"
#include "port/oracle/OracleHashLog.h"
#include "port/oracle/OracleIdentityHash.h"
#include "port/oracle/OracleReplay.h"
#include "port/oracle/OracleArchiveHash.h"
#include "port/oracle/OracleCoverage.h"
#include "port/oracle/OracleCGlobals.h"
#include "port/oracle/OracleVerify.h"
#include "port/oracle/OracleDump.h"
#include "port/oracle/OracleSetupRace.h"
#include "port/oracle/OracleAudioOrder.h"

#include <cstddef> // offsetof (--print-offsets)

static int gFailures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++gFailures;                                                         \
        }                                                                        \
    } while (0)

static void test_guard_table(); // 1.2.2; later sub-phases add test_* functions and one call each in main()
static void test_guard_fatal_before_pin(); // 1.3 (tower note on 1.2)
static void test_fnv_known_answers();      // 1.3
static void test_recording_round_trip();   // 1.3.1
static void test_recording_bad_input();    // 1.3.1
static void test_cli_parse();              // 1.3.2
static void test_hasher_scalars();         // 1.4.1
static void test_hasher_put_and_paths();   // 1.4.1
static void test_hash_log_format();        // 1.4.4
static void test_hash_log_writer();        // 1.4.4
static void test_mod_list_hash();          // 1.4.5 probes 3-4
static void test_config_hash();            // 1.4.5 probe 2
static void test_cvar_sweep();             // 1.4.5 probe 2: re-runs the sweep over src/ (critic)
static void test_cli_probe_flags();        // 1.4.5 probe 1
static void test_replay_compat();          // 1.5.2
static void test_replay_cursor();          // 1.5.2
static void test_apply_pads_keeps_gyro();  // 1.5.2
static void test_replay_hash_log_path();   // 1.5.4
static void test_zip_content_hash();       // 1.5 amendment: portArchiveHash = content hash
static void test_coverage_parser();        // 1.4b.2: the source-text member parser on a fixture (its positive control)
static void test_subclass_coverage();      // 1.4b.2: 0 unclassified / 0 stale / 0 duplicated (critic)
static int print_coverage();               // 1.4b.2: --print-coverage, the source-text member list (vs. the clang dump)
static void test_cglobal_parser();         // 1.4c.2: the C definition scanner on a fixture (its positive control)
static void test_cglobal_coverage();       // 1.4c.2: every C definition in exactly one table (critic)
static void test_hash_dispatch();          // 1.4c.2: every HashState / HashStatics owner is called (critic)
static void test_pool_gates();             // 1.4c: every pool-content owner has one kPoolGates row (critic)
static void test_cpp_global_rows();        // 1.4c.1 e: no stale C++ global row; every hashed one is hashed
static void test_cglobal_walk();           // 1.4c.3: every kCGlobalsHashed row is hashed by name in the walk
static int print_cglobals();               // 1.4c.2: --print-cglobals, the source-text definition list (vs. the IR)
static void test_hasher_string_sink();     // 1.6.0-A: a string's bytes reach the sink; the hash is unchanged
static void test_verify_reader();          // 1.6.1: the .mk64hash v1 reader and comparator, case by case
static void test_verify_fixtures();        // 1.6.1: the committed fixtures through VerifyFiles
static void test_verify_cli();             // 1.6.3 / 1.6.4: --oracle-verify usage, --oracle-dump-at parsing (D5)
static void test_dump_format();            // 1.6.4: FormatDumpValue, locale-proof
static void test_dump_file();              // 1.6.4: DumpSink on a walk, the dump file's header / trailer / path
static void test_menu_texture_cache_excluded(); // 1.6 FINDING B: the menu texture cache depends on the drawn build string
static void test_verify_groups_order();    // 1.6 should-fix S3 (tower T4): same count, two names swapped = GROUPS
static void test_setup_race_decisions();   // 1.7.1: record / replay / legacy / override, and the 22026 alias
static void test_setup_race_events();      // 1.7.3: the SETUP_RACE iterations and --oracle-info's listing
static void test_cli_seed_flags();         // 1.7.3: --oracle-seed-override, --oracle-seed record-only, --oracle-no-seed-write
static void test_seed_alias_classes();     // 1.7 review: every pair of seeds random_u16 maps to one stream (critic)
static void test_replay_past_end();        // 1.7 review: "past the end" holds AT the hook of iteration N = pads.size()
static void test_seed_override_problem();  // 1.7 review: a vacuous / legacy override is refused at load, raced or not
static void test_audio_schedule();         // 1.6b.4: the default order is the fix; every plan runs exactly one audio frame
static void test_cli_audio_schedule();     // 1.6b.4: --oracle-probe-audio-concurrent, the order before the fix (A/B control)
static void test_audio_glue_critic();      // 1.6b.4: the glue checker on fixture text (its positive control)
static void test_accept_compiler();        // 1.6b L6: --oracle-accept-compiler accepts the recorded compiler, exactly, and nothing else
static void test_cli_accept_compiler();    // 1.6b L6: the flag on the command line (replay only, a value, never beside a no-window mode)
static void test_accept_glue_critic();     // 1.6b L6: the load-path checker on fixture text (its positive control)
static void test_accept_glue();            // 1.6b L6: EnsureLoaded passes the flag, refuses a wrong one, logs the acceptance (critic)
static void test_audio_glue();             // 1.6b.4: push_frame / thread5_iteration follow the plan, nothing else (critic)

int main(int argc, char** argv) {
    // Packed offsets measured by the compiler that writes the files (FASE 1.5 Validation Commands): a byte patch of a
    // .mk64rec takes its offset from here, never from a table.
    if (argc > 1 && std::strcmp(argv[1], "--print-offsets") == 0) {
        std::printf("offsetof tickLogic=%zu\n", offsetof(oracle::Header, tickLogic));
        std::printf("sizeof Header=%zu\n", sizeof(oracle::Header));
        std::printf("sizeof PadsRecord=%zu\n", sizeof(oracle::PadsRecord));
        std::printf("offsetof PadsRecord.pads=%zu\n", offsetof(oracle::PadsRecord, pads));
        std::printf("sizeof Pad=%zu\n", sizeof(oracle::Pad));
        std::printf("offsetof Pad.stick_x=%zu\n", offsetof(oracle::Pad, stick_x));
        return 0;
    }
    if (argc > 1 && std::strcmp(argv[1], "--print-coverage") == 0) {
        return print_coverage();
    }
    if (argc > 1 && std::strcmp(argv[1], "--print-cglobals") == 0) {
        return print_cglobals();
    }
    test_guard_table();
    test_guard_fatal_before_pin();
    test_fnv_known_answers();
    test_recording_round_trip();
    test_recording_bad_input();
    test_cli_parse();
    test_hasher_scalars();
    test_hasher_put_and_paths();
    test_hash_log_format();
    test_hash_log_writer();
    test_mod_list_hash();
    test_config_hash();
    test_cvar_sweep();
    test_cli_probe_flags();
    test_replay_compat();
    test_replay_cursor();
    test_apply_pads_keeps_gyro();
    test_replay_hash_log_path();
    test_zip_content_hash();
    test_coverage_parser();
    test_subclass_coverage();
    test_cglobal_parser();
    test_cglobal_coverage();
    test_hash_dispatch();
    test_pool_gates();
    test_cpp_global_rows();
    test_cglobal_walk();
    test_hasher_string_sink();
    test_verify_reader();
    test_verify_fixtures();
    test_verify_cli();
    test_dump_format();
    test_dump_file();
    test_menu_texture_cache_excluded();
    test_verify_groups_order();
    test_setup_race_decisions();
    test_setup_race_events();
    test_cli_seed_flags();
    test_seed_alias_classes();
    test_replay_past_end();
    test_seed_override_problem();
    test_audio_schedule();
    test_cli_audio_schedule();
    test_audio_glue_critic();
    test_audio_glue();
    test_accept_compiler();
    test_cli_accept_compiler();
    test_accept_glue_critic();
    test_accept_glue();
    std::printf("oracle_tests: %d failure(s)\n", gFailures);
    return gFailures == 0 ? 0 : 1;
}

// A result that changed nothing: the input passed through and no flag is raised.
static bool unchanged(const OracleGuardInput& in, const OracleGuardOutput& out) {
    return out.tickLogic == in.tickLogic && out.controller1Unplugged == in.controller1Unplugged && !out.fatal &&
           out.fatalReason == nullptr && !out.pinnedTick && !out.forcedController;
}

static bool fatalNaming(const OracleGuardOutput& out, const char* what) {
    return out.fatal && out.fatalReason != nullptr && std::strstr(out.fatalReason, what) != nullptr;
}

// Input order: { tickLogic, controller1Unplugged, debugMenuSelection, editorEnabled, freecam }
static void test_guard_table() {
    // 1. gTickLogic moved off 2 (the toolbar's "+") → pinned back, flagged.
    {
        OracleGuardInput in{ 3, 0, 1, 0, 0 };
        OracleGuardOutput out = Oracle_DecideGuards(in);
        CHECK(out.tickLogic == ORACLE_TICK_LOGIC);
        CHECK(out.pinnedTick);
        CHECK(!out.forcedController);
        CHECK(!out.fatal);
    }
    // 2. controller 1 reported unplugged → forced present, flagged (defensive: the port always sets bit 0).
    {
        OracleGuardInput in{ 2, 1, 1, 0, 0 };
        OracleGuardOutput out = Oracle_DecideGuards(in);
        CHECK(out.controller1Unplugged == 0);
        CHECK(out.forcedController);
        CHECK(!out.pinnedTick);
        CHECK(!out.fatal);
    }
    // 3. debug launch (gDebugMenuSelection == DEBUG_MENU_OPTION_SELECTED) → fatal.
    {
        OracleGuardOutput out = Oracle_DecideGuards(OracleGuardInput{ 2, 0, DEBUG_MENU_SELECTED, 0, 0 });
        CHECK(fatalNaming(out, "gDebugMenuSelection"));
    }
    // 4. Track Editor on → fatal.
    {
        OracleGuardOutput out = Oracle_DecideGuards(OracleGuardInput{ 2, 0, 1, 1, 0 });
        CHECK(fatalNaming(out, "gEditorEnabled"));
    }
    // 5. freecam on → fatal (spec consequence #3).
    {
        OracleGuardOutput out = Oracle_DecideGuards(OracleGuardInput{ 2, 0, 1, 0, 1 });
        CHECK(fatalNaming(out, "gFreecam"));
    }
    // 6. normal play (gDebugMenuSelection = gEnableDebugMode + 1 = 2) → nothing changes, nothing flagged.
    {
        OracleGuardInput in{ 2, 0, 2, 0, 0 };
        CHECK(unchanged(in, Oracle_DecideGuards(in)));
    }
    // Edge: the other normal value (debug mode off → 1) also passes; only 0x40 is fatal.
    {
        OracleGuardInput in{ 2, 0, 1, 0, 0 };
        CHECK(unchanged(in, Oracle_DecideGuards(in)));
    }
    // Edge: an absurd injected value is pinned the same way (the pin is per call, not per write).
    {
        OracleGuardOutput out = Oracle_DecideGuards(OracleGuardInput{ 10000, 0, 1, 0, 0 });
        CHECK(out.tickLogic == ORACLE_TICK_LOGIC);
        CHECK(out.pinnedTick);
    }
}

// Tower note on 1.2: a refused session is decided BEFORE anything is pinned or forced, so a fatal output never carries a
// half-applied decision, and the fatal reasons are checked in a fixed order (debug launch, editor, freecam).
static void test_guard_fatal_before_pin() {
    {
        OracleGuardOutput out = Oracle_DecideGuards(OracleGuardInput{ 3, 1, DEBUG_MENU_SELECTED, 1, 1 });
        CHECK(fatalNaming(out, "gDebugMenuSelection"));
        CHECK(out.tickLogic == 3);
        CHECK(out.controller1Unplugged == 1);
        CHECK(!out.pinnedTick);
        CHECK(!out.forcedController);
    }
    {
        OracleGuardOutput out = Oracle_DecideGuards(OracleGuardInput{ 3, 1, 1, 1, 1 });
        CHECK(fatalNaming(out, "gEditorEnabled"));
        CHECK(out.tickLogic == 3 && !out.pinnedTick && !out.forcedController);
    }
    {
        OracleGuardOutput out = Oracle_DecideGuards(OracleGuardInput{ 3, 1, 1, 0, 1 });
        CHECK(fatalNaming(out, "gFreecam"));
        CHECK(out.tickLogic == 3 && !out.pinnedTick && !out.forcedController);
    }
}

// FNV-1a-64 published test vectors.
static void test_fnv_known_answers() {
    auto fnv = [](const char* s) {
        oracle::Hasher h;
        h.bytes(s, std::strlen(s));
        return h.value();
    };
    CHECK(fnv("") == 0xcbf29ce484222325ull);
    CHECK(fnv("a") == 0xaf63dc4c8601ec8cull);
    CHECK(fnv("foobar") == 0x85944171f73967e8ull);
}

namespace {

std::filesystem::path TempPath(const char* name) {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "mk64-oracle-tests";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::filesystem::path p = dir / name;
    std::filesystem::remove(p, ec);
    return p;
}

oracle::Header SampleHeader() {
    oracle::Header h{};
    std::memcpy(h.magic, oracle::kMagic, sizeof h.magic);
    h.version = oracle::kVersion;
    h.headerBytes = sizeof(oracle::Header);
    std::snprintf(h.buildVersion, sizeof h.buildVersion, "%s", "test-build");
    std::snprintf(h.compiler, sizeof h.compiler, "%s", "test-compiler");
    std::snprintf(h.buildType, sizeof h.buildType, "%s", "Release");
    std::snprintf(h.platform, sizeof h.platform, "%s", "test-platform");
    h.gameArchiveHash = 0x1111111111111111ull;
    h.portArchiveHash = 0x2222222222222222ull;
    h.binaryHash = 0x3333333333333333ull;
    h.fpWord = 0x0000020000000000ull;
    h.tickLogic = 2;
    h.skipIntro = 1;
    h.seed = 0x1234;
    return h;
}

// Deterministic, varied pads: every field (including negative sticks) changes with the iteration and the slot.
oracle::Pad SamplePad(uint32_t it, int slot) {
    oracle::Pad p;
    p.button = (uint16_t) (it * 7u + (uint32_t) slot * 0x1111u);
    p.stick_x = (int8_t) (int) ((it + (uint32_t) slot) % 256u - 128);
    p.stick_y = (int8_t) (int) ((it * 3u + (uint32_t) slot) % 256u - 128);
    p.right_stick_x = (int8_t) (int) ((it * 5u + (uint32_t) slot) % 256u - 128);
    p.right_stick_y = (int8_t) (int) ((it * 11u + (uint32_t) slot) % 256u - 128);
    return p;
}

bool WriteSample(const std::filesystem::path& path, uint32_t records, bool withEvent, bool closeIt) {
    oracle::Writer w;
    if (!w.open(path.string(), SampleHeader())) {
        return false;
    }
    for (uint32_t it = 0; it < records; it++) {
        oracle::Pad pads[4];
        for (int s = 0; s < 4; s++) {
            pads[s] = SamplePad(it, s);
        }
        if (!w.writePads(it, pads)) {
            return false;
        }
        if (withEvent && it == records / 2 && !w.writeEvent(oracle::kRecSetupRace, it)) {
            return false;
        }
    }
    return closeIt ? w.close() : w.flush();
}

void PatchBytes(const std::filesystem::path& path, std::streamoff offset, const void* data, size_t n) {
    std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(offset);
    f.write(static_cast<const char*>(data), (std::streamsize) n);
}

void AppendBytes(const std::filesystem::path& path, const void* data, size_t n) {
    std::ofstream f(path, std::ios::app | std::ios::binary);
    f.write(static_cast<const char*>(data), (std::streamsize) n);
}

bool Contains(const std::string& s, const char* what) {
    return s.find(what) != std::string::npos;
}

// Non-throwing filesystem helpers: a missing file must fail a CHECK, never abort the whole suite.
uintmax_t FileSize(const std::filesystem::path& p) {
    std::error_code ec;
    const uintmax_t n = std::filesystem::file_size(p, ec);
    return ec ? UINTMAX_MAX : n;
}

bool Truncate(const std::filesystem::path& p, uintmax_t n) {
    std::error_code ec;
    std::filesystem::resize_file(p, n, ec);
    return !ec;
}

} // namespace

static void test_recording_round_trip() {
    const auto path = TempPath("round-trip.mk64rec");
    CHECK(WriteSample(path, 1000, true, true));
    CHECK(FileSize(path) == 192u + 29u * 1000u + 5u + 1u);

    oracle::Recording r;
    std::string err;
    CHECK(oracle::read(path.string(), r, err));
    CHECK(r.cleanEnd);
    const oracle::Header h = SampleHeader();
    CHECK(std::memcmp(&r.header, &h, sizeof h) == 0);
    CHECK(r.pads.size() == 1000);
    bool allEqual = r.pads.size() == 1000;
    for (uint32_t it = 0; allEqual && it < 1000; it++) {
        oracle::PadsRecord want{ oracle::kRecPads, it, {} };
        for (int s = 0; s < 4; s++) {
            want.pads[s] = SamplePad(it, s);
        }
        allEqual = std::memcmp(&r.pads[it], &want, sizeof want) == 0;
    }
    CHECK(allEqual);
    CHECK(r.events.size() == 1);
    CHECK(r.events.size() == 1 && r.events[0].type == oracle::kRecSetupRace && r.events[0].iteration == 500);

    // A recording with zero iterations (immediate quit): header + kRecEnd only.
    const auto empty = TempPath("empty.mk64rec");
    CHECK(WriteSample(empty, 0, false, true));
    CHECK(FileSize(empty) == 192u + 1u);
    oracle::Recording e;
    CHECK(oracle::read(empty.string(), e, err));
    CHECK(e.pads.empty() && e.events.empty() && e.cleanEnd);

    // close() is idempotent: a second call writes nothing more.
    const auto twice = TempPath("close-twice.mk64rec");
    {
        oracle::Writer w;
        CHECK(w.open(twice.string(), SampleHeader()));
        // Review fix 1: the header is on disk as soon as open() returns, so a native crash before the first periodic flush
        // still leaves the build identity readable.
        CHECK(FileSize(twice) == 192u);
        CHECK(w.close());
        CHECK(w.close());
        CHECK(!w.isOpen());
    }
    CHECK(FileSize(twice) == 192u + 1u);
}

static void test_recording_bad_input() {
    std::string err;
    {
        const auto path = TempPath("bad-magic.mk64rec");
        CHECK(WriteSample(path, 3, false, true));
        const char x = 'X';
        PatchBytes(path, 0, &x, 1);
        oracle::Recording r;
        err.clear();
        CHECK(!oracle::read(path.string(), r, err));
        CHECK(Contains(err, "magic"));
    }
    {
        const auto path = TempPath("bad-version.mk64rec");
        CHECK(WriteSample(path, 3, false, true));
        const uint32_t v = 2;
        PatchBytes(path, 8, &v, sizeof v);
        oracle::Recording r;
        err.clear();
        CHECK(!oracle::read(path.string(), r, err));
        CHECK(Contains(err, "version"));
    }
    {
        // Review fix 2: a header extension longer than the file is a truncated header, not an empty recording.
        const auto path = TempPath("header-past-eof.mk64rec");
        CHECK(WriteSample(path, 3, false, true));
        const uint32_t hb = 0x1000;
        PatchBytes(path, 12, &hb, sizeof hb);
        oracle::Recording r;
        err.clear();
        CHECK(!oracle::read(path.string(), r, err));
        CHECK(Contains(err, "header"));
    }
    {
        const auto path = TempPath("bad-header-bytes.mk64rec");
        CHECK(WriteSample(path, 3, false, true));
        const uint32_t hb = 100;
        PatchBytes(path, 12, &hb, sizeof hb);
        oracle::Recording r;
        err.clear();
        CHECK(!oracle::read(path.string(), r, err));
        CHECK(Contains(err, "headerBytes"));
    }
    {
        const auto path = TempPath("short-header.mk64rec");
        CHECK(WriteSample(path, 3, false, true));
        CHECK(Truncate(path, 100));
        oracle::Recording r;
        err.clear();
        CHECK(!oracle::read(path.string(), r, err));
        CHECK(Contains(err, "header"));
    }
    {
        // Truncated mid-record (a crash): the complete records are kept, cleanEnd stays false, read() succeeds.
        const auto path = TempPath("truncated.mk64rec");
        CHECK(WriteSample(path, 10, false, true));
        CHECK(Truncate(path, 192u + 29u * 5u + 10u));
        oracle::Recording r;
        CHECK(oracle::read(path.string(), r, err));
        CHECK(r.pads.size() == 5);
        CHECK(!r.cleanEnd);
        CHECK(r.pads.size() == 5 && r.pads[4].iteration == 4);
    }
    {
        // A partial file left by flush() (Oracle_Abort): no kRecEnd, every record complete.
        const auto path = TempPath("flushed.mk64rec");
        CHECK(WriteSample(path, 300, false, false));
        oracle::Recording r;
        CHECK(oracle::read(path.string(), r, err));
        CHECK(r.pads.size() == 300);
        CHECK(!r.cleanEnd);
    }
    {
        const auto path = TempPath("unknown-type.mk64rec");
        CHECK(WriteSample(path, 2, false, false));
        const uint8_t t = 0x7E;
        AppendBytes(path, &t, 1);
        oracle::Recording r;
        err.clear();
        CHECK(!oracle::read(path.string(), r, err));
        CHECK(Contains(err, "record type"));
    }
    {
        oracle::Recording r;
        err.clear();
        CHECK(!oracle::read((std::filesystem::temp_directory_path() / "mk64-no-such-dir" / "x.mk64rec").string(), r, err));
        CHECK(!err.empty());
    }
    {
        oracle::Writer w;
        CHECK(!w.open((std::filesystem::temp_directory_path() / "mk64-no-such-dir" / "x.mk64rec").string(), SampleHeader()));
        CHECK(!w.lastError.empty());
        oracle::Pad pads[4]{};
        CHECK(!w.writePads(0, pads)); // never opened
    }
}

namespace {

// Runs Oracle_ParseArgsInto on a fresh config; argv[0] is the program name.
int Parse(std::vector<std::string> args, OracleConfig& cfg) {
    args.insert(args.begin(), "SpaghettiKart");
    std::vector<char*> argv;
    for (auto& a : args) {
        argv.push_back(a.data());
    }
    argv.push_back(nullptr);
    cfg = OracleConfig{};
    return Oracle_ParseArgsInto((int) args.size(), argv.data(), cfg);
}

} // namespace

static void test_cli_parse() {
    OracleConfig cfg;
    CHECK(Parse({}, cfg) == -1 && cfg.mode == OracleMode::Off);
    CHECK(Parse({ "-psn_0_12345", "--some-other-flag" }, cfg) == -1 && cfg.mode == OracleMode::Off); // non-oracle argv ignored

    CHECK(Parse({ "--oracle-record", "x.mk64rec" }, cfg) == -1);
    CHECK(cfg.mode == OracleMode::Record && cfg.recordPath == "x.mk64rec" && cfg.hashLogPath == "x.mk64rec.mk64hash");
    CHECK(Parse({ "--oracle-record", "x.mk64rec", "--oracle-hash-log", "h.mk64hash" }, cfg) == -1 && cfg.hashLogPath == "h.mk64hash");
    CHECK(Parse({ "--oracle-replay", "r.mk64rec" }, cfg) == -1);
    CHECK(cfg.mode == OracleMode::Replay && cfg.replayPath == "r.mk64rec" && cfg.hashLogPath == "r.mk64rec.mk64hash");

    CHECK(Parse({ "--oracle-bogus" }, cfg) == 2);
    CHECK(Parse({ "--oracle-record" }, cfg) == 2);                             // missing value: returns, never _Exit
    CHECK(Parse({ "--oracle-record", "a", "--oracle-replay", "b" }, cfg) == 2); // two modes

    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-tick-at", "5" }, cfg) == 2); // never in a recording
    CHECK(Parse({ "--oracle-probe-tick-at", "5" }, cfg) == 2);                         // nor with the oracle off
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-tick-at", "5" }, cfg) == -1 && cfg.probeTickAt == 5);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-tick-at", "-3" }, cfg) == 2);
    // Review fixes 8-9: the probe iteration is decimal (spec: base 10) and >= 1 — iteration 0 is the startup read, which no
    // guard call precedes, so N = 0 could never fire.
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-tick-at", "010" }, cfg) == -1 && cfg.probeTickAt == 10);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-tick-at", "0x10" }, cfg) == 2);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-tick-at", "0" }, cfg) == 2);
    // Review fix 5: a flag is never taken as another flag's value.
    CHECK(Parse({ "--oracle-record", "--oracle-seed", "5" }, cfg) == 2);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-hash-log", "--oracle-exit-at-end" }, cfg) == 2);

    CHECK(Parse({ "--oracle-record", "x", "--oracle-seed", "0x4321" }, cfg) == -1 && cfg.seed == 0x4321);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-seed", "70000" }, cfg) == 2); // > 0xFFFF: refused, not truncated
    CHECK(Parse({ "--oracle-record", "x", "--oracle-seed", "12abc" }, cfg) == 2);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-dump-at", "40" }, cfg) == -1 && cfg.dumpAtIteration == 40);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-dump-at", "abc" }, cfg) == 2);
    // The rest of --oracle-dump-at (decimal only, FASE 1.6 D5) is test_verify_cli.
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-exit-at-end" }, cfg) == -1 && cfg.exitAtEnd);

    // FASE 1.6: the real verifier. Two missing files: cannot-open (2); one file: the usage error (2); a valid pair: not 2.
    CHECK(Parse({ "--oracle-verify", "/nonexistent-a.mk64hash", "/nonexistent-b.mk64hash" }, cfg) == 2);
    CHECK(Parse({ "--oracle-verify", "a" }, cfg) == 2);
    {
        const std::string fx = ORACLE_FIXTURES_DIR;
        CHECK(Parse({ "--oracle-verify", fx + "/verify-identical-a.mk64hash", fx + "/verify-identical-b.mk64hash" }, cfg) == 0);
        CHECK(Parse({ "--oracle-verify", fx + "/verify-diverge-17-players-a.mk64hash",
                      fx + "/verify-diverge-17-players-b.mk64hash" }, cfg) == 1);
    }
    CHECK(Parse({ "--oracle-info", (std::filesystem::temp_directory_path() / "mk64-no-such-dir" / "x").string() }, cfg) == 2);
    const auto rec = TempPath("cli-info.mk64rec");
    CHECK(WriteSample(rec, 4, true, true));
    CHECK(Parse({ "--oracle-info", rec.string() }, cfg) == 0);
    // Review fix 6: a no-window mode validates the whole command line first, and does not combine with a game mode.
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-bogus" }, cfg) == 2);
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-record", "x" }, cfg) == 2);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-info", rec.string() }, cfg) == 2);
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.4 — state hash. Expected values computed independently (Python FNV-1a-64 over struct.pack('<…')), never by the
// code under test.

namespace {

uint64_t HashOf(void (*fill)(oracle::Hasher&)) {
    oracle::Hasher h;
    fill(h);
    return h.value();
}

uint64_t BytesHash(std::initializer_list<uint8_t> b) {
    oracle::Hasher h;
    for (uint8_t x : b) {
        h.bytes(&x, 1);
    }
    return h.value();
}

struct RecordingSink : oracle::FieldSink {
    struct Field {
        std::string path;
        std::string type;
        uint64_t bits;
    };
    std::vector<Field> fields;
    void field(const std::string& path, const char* type, uint64_t bits) override {
        fields.push_back(Field{ path, type, bits });
    }
};

std::string ReadFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

} // namespace

static void test_hasher_scalars() {
    // Little-endian canonical form, independent of the host.
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteU32(0x01020304u); }) == 0xb345225e3644edb5ull);
    CHECK(BytesHash({ 0x04, 0x03, 0x02, 0x01 }) == 0xb345225e3644edb5ull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteU16(0x1234); }) == 0x07ee9e07b4b1c883ull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteU64(0x0102030405060708ull); }) == 0x0c6d4496e17859d5ull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteS8(-1); }) == 0xaf64724c8602eb6eull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteS16(-2); }) == 0x0a9dc907b6fa303aull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteS32(-3); }) == 0x3e39765878c1e873ull);
    // Bit patterns, not values: -0.0 and 0.0 compare equal as floats and must NOT hash equal.
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteF32(0.0f); }) == 0x4d25767f9dce13f5ull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteF32(-0.0f); }) == 0x4d24f67f9dcd3a75ull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteF64(0.0); }) == 0xa8c7f832281a39c5ull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteF64(-0.0); }) == 0xa8c7783228196045ull);
    CHECK(HashOf([](oracle::Hasher& h) { h.WriteF32(1.5f); }) == 0x4a98c77f9ba36558ull);
    {
        oracle::Hasher h;
        h.WriteU32(1);
        h.WriteU8(2);
        CHECK(h.byteCount() == 5);
    }
    // Named writers hash exactly like the unnamed ones, with or without a sink.
    {
        RecordingSink sink;
        oracle::Hasher named(&sink);
        named.WriteF32("x", -0.0f);
        named.WriteS16("y", -2);
        oracle::Hasher plain;
        plain.WriteF32(-0.0f);
        plain.WriteS16(-2);
        CHECK(named.value() == plain.value());
        CHECK(sink.fields.size() == 2);
        CHECK(sink.fields.size() == 2 && sink.fields[0].path == "x" && sink.fields[0].type == "f32" &&
              sink.fields[0].bits == 0x80000000ull);
        CHECK(sink.fields.size() == 2 && sink.fields[1].type == "s16" && sink.fields[1].bits == 0xfffeull);
    }
    // `all` = FNV over the group values as LE u64 (eleven groups since FASE 1.4c; python3 FNV-1a over
    // struct.pack('<Q'), which also reproduces the values this test pinned before: nine groups 0x60b3e1fa9c9c0ca4 /
    // 0x3ecb33e15783bec5, ten groups 0xcedc94dfee39ee6e / 0xf14b84b8290b8965).
    {
        uint64_t g[oracle::kGroupCount];
        for (int i = 0; i < oracle::kGroupCount; i++) {
            g[i] = (uint64_t) (i + 1);
        }
        CHECK(oracle::Combine(g) == 0x36d17bacf6abed05ull);
        uint64_t z[oracle::kGroupCount] = {};
        CHECK(oracle::Combine(z) == 0x7479744ad77ee805ull);
    }
    {
        oracle::GroupHashes a{};
        oracle::GroupHashes b{};
        CHECK(oracle::DifferingGroups(a, b) == 0);
        b.g[oracle::kRng] = 1;
        b.g[oracle::kRaceArrays] = 1;
        b.all = 7; // `all` is not a group of its own
        CHECK(oracle::DifferingGroups(a, b) == ((1u << oracle::kRng) | (1u << oracle::kRaceArrays)));
    }
    CHECK(oracle::kGroupCount == 11);
    CHECK(std::string(oracle::kGroupNames[0]) == "rng" && std::string(oracle::kGroupNames[8]) == "racearrays");
    CHECK(std::string(oracle::kGroupNames[9]) == "world" && oracle::kWorld == 9); // FASE 1.4b
    // FASE 1.4c (index guarded: a wrong count must fail here, not read past kGroupNames)
    CHECK(oracle::kGroupCount > 10 && std::string(oracle::kGroupNames[oracle::kGroupCount > 10 ? 10 : 0]) == "cglobals" &&
          oracle::kCGlobals == 10);
}

namespace {
enum class E16 : uint16_t { A = 0x1234 };
enum E32 { kE32 = 7 };
} // namespace

static void test_hasher_put_and_paths() {
    // put() dispatches on the type's size and signedness, never on the exact type name.
    auto same = [](void (*a)(oracle::Hasher&), void (*b)(oracle::Hasher&)) { return HashOf(a) == HashOf(b); };
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", (uint16_t) 0x1234); }, [](oracle::Hasher& h) { h.WriteU16(0x1234); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", true); }, [](oracle::Hasher& h) { h.WriteU8(1); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", false); }, [](oracle::Hasher& h) { h.WriteU8(0); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", E16::A); }, [](oracle::Hasher& h) { h.WriteU16(0x1234); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", kE32); }, [](oracle::Hasher& h) { h.WriteU32(7); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", (size_t) 5); }, [](oracle::Hasher& h) { h.WriteU64(5); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", (long) -1); }, [](oracle::Hasher& h) { h.WriteU64(~0ull); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", 'a'); }, [](oracle::Hasher& h) { h.WriteU8('a'); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", (int16_t) -2); }, [](oracle::Hasher& h) { h.WriteS16(-2); }));
    CHECK(same([](oracle::Hasher& h) { oracle::put(h, "x", -0.0); }, [](oracle::Hasher& h) { h.WriteF64(-0.0); }));
    CHECK(same(
        [](oracle::Hasher& h) {
            const uint8_t a[3] = { 1, 2, 3 };
            oracle::put(h, "a", a);
        },
        [](oracle::Hasher& h) { h.bytes("\x01\x02\x03", 3); }));

    // The sink sees dotted / indexed paths; the hash does not depend on the sink.
    {
        RecordingSink sink;
        oracle::Hasher h(&sink);
        const float pos[3] = { 1.0f, -0.0f, 2.5f };
        {
            oracle::Hasher::Scope a(h, "p");
            oracle::Hasher::Scope b(h, (size_t) 2);
            oracle::put(h, "pos", pos);
        }
        const float m[2][2] = { { 0.0f, 0.0f }, { 3.0f, 0.0f } };
        oracle::put(h, "m", m);
        oracle::put(h, "top", (int32_t) -1);
        CHECK(sink.fields.size() == 8);
        if (sink.fields.size() == 8) {
            CHECK(sink.fields[0].path == "p[2].pos[0]" && sink.fields[0].type == "f32" && sink.fields[0].bits == 0x3f800000ull);
            CHECK(sink.fields[1].path == "p[2].pos[1]" && sink.fields[1].bits == 0x80000000ull);
            CHECK(sink.fields[2].path == "p[2].pos[2]");
            CHECK(sink.fields[3].path == "m[0][0]");
            CHECK(sink.fields[5].path == "m[1][0]" && sink.fields[5].bits == 0x40400000ull);
            CHECK(sink.fields[7].path == "top" && sink.fields[7].type == "s32" && sink.fields[7].bits == 0xffffffffull);
        }
        oracle::Hasher plain;
        oracle::put(plain, "pos", pos);
        oracle::put(plain, "m", m);
        oracle::put(plain, "top", (int32_t) -1);
        CHECK(plain.value() == h.value());
    }
}

namespace {

oracle::Header MetaHeader() {
    oracle::Header h = SampleHeader();
    std::snprintf(h.buildVersion, sizeof h.buildVersion, "%s", "base-5073d2e-17-g04dd07156");
    std::snprintf(h.platform, sizeof h.platform, "%s", "macos-arm64");
    std::snprintf(h.compiler, sizeof h.compiler, "%s", "clang 17.0.0 (clang-1700.6.4.2)");
    h.configHash = 0x4444444444444444ull;
    h.modListHash = 0x5555555555555555ull;
    return h;
}

oracle::GroupHashes SampleGroups() {
    oracle::GroupHashes g{};
    for (int i = 0; i < oracle::kGroupCount; i++) {
        g.g[i] = 0x0123456789abcdefull + (uint64_t) i;
    }
    g.all = 0xfedcba9876543210ull;
    return g;
}

// FASE 1.6 D1: line 4 names the binary that WROTE the log (record: the recording's own identity, so this equals line 2).
const char* kMetaExpected =
    "MK64HASH 1\n"
    "# build=base-5073d2e-17-g04dd07156 platform=macos-arm64 buildType=Release compiler=clang_17.0.0_(clang-1700.6.4.2) "
    "binaryHash=0x3333333333333333\n"
    "# tickLogic=2 seed=0x1234 fpWord=0x0000020000000000 configHash=0x4444444444444444 modListHash=0x5555555555555555 "
    "gameArchiveHash=0x1111111111111111 portArchiveHash=0x2222222222222222\n"
    "# writerBuild=base-5073d2e-17-g04dd07156 writerPlatform=macos-arm64 writerBuildType=Release "
    "writerCompiler=clang_17.0.0_(clang-1700.6.4.2) writerBinaryHash=0x3333333333333333\n"
    "# groups=rng,race,players,controllers,objects,actors,oobjects,cameras,racearrays,world,cglobals,all\n";

const char* kLine7Expected =
    "7 rng=0123456789abcdef race=0123456789abcdf0 players=0123456789abcdf1 controllers=0123456789abcdf2 "
    "objects=0123456789abcdf3 actors=0123456789abcdf4 oobjects=0123456789abcdf5 cameras=0123456789abcdf6 "
    "racearrays=0123456789abcdf7 world=0123456789abcdf8 cglobals=0123456789abcdf9 all=fedcba9876543210\n";

} // namespace

static void test_hash_log_format() {
    // Every metadata token is key=value: the compiler's spaces become '_' (1.6 splits `# ` lines on spaces).
    CHECK(oracle::FormatHashLogHeader(MetaHeader()) == kMetaExpected);
    {
        oracle::Header h = MetaHeader();
        std::memset(h.buildVersion, 'x', sizeof h.buildVersion); // full width, no NUL: must not run into `compiler`
        h.platform[0] = '\x01';
        const std::string head = oracle::FormatHashLogHeader(h);
        CHECK(Contains(head, ("# build=" + std::string(sizeof h.buildVersion, 'x') + " platform=_acos-arm64 ").c_str()));
    }
    // FASE 1.6 D1 (S2): a replay keeps the RECORDING's line 2 and names the REPLAYER on line 4.
    {
        oracle::Header live = MetaHeader();
        std::snprintf(live.buildVersion, sizeof live.buildVersion, "%s", "replayer-build");
        std::snprintf(live.buildType, sizeof live.buildType, "%s", "Debug");
        std::snprintf(live.platform, sizeof live.platform, "%s", "windows-x64");
        std::snprintf(live.compiler, sizeof live.compiler, "%s", "msvc 19");
        live.binaryHash = 0x9999999999999999ull;
        const std::string head = oracle::FormatHashLogHeader(MetaHeader(), live);
        CHECK(Contains(head, "# build=base-5073d2e-17-g04dd07156 platform=macos-arm64 buildType=Release "));
        CHECK(Contains(head, "binaryHash=0x3333333333333333\n"));
        CHECK(Contains(head, "# writerBuild=replayer-build writerPlatform=windows-x64 writerBuildType=Debug "
                             "writerCompiler=msvc_19 writerBinaryHash=0x9999999999999999\n# groups="));
        CHECK(oracle::FormatHashLogHeader(MetaHeader(), MetaHeader()) == kMetaExpected);
    }
    char line[512];
    const int n = oracle::FormatHashLine(line, sizeof line, 7, SampleGroups());
    CHECK(n == (int) std::strlen(kLine7Expected));
    CHECK(n > 0 && std::string(line, (size_t) n) == kLine7Expected);
    CHECK(oracle::FormatHashLine(line, 40, 7, SampleGroups()) == -1); // never a silently cut line
    CHECK(oracle::FormatHashLogEnd(1801) == "END 1801\n");
}

static void test_hash_log_writer() {
    const auto path = TempPath("writer.mk64hash");
    {
        oracle::HashLogWriter w;
        CHECK(w.open(path.string(), MetaHeader()));
        CHECK(ReadFile(path) == kMetaExpected); // the header is on disk at open()
        oracle::GroupHashes g = SampleGroups();
        CHECK(w.write(0, g));
        CHECK(w.write(1, g));
        // Alignment: line k carries iteration k — a skipped or repeated iteration is refused, never written.
        CHECK(!w.write(3, g));
        CHECK(Contains(w.lastError, "misalignment"));
        CHECK(!w.write(1, g));
        CHECK(w.write(2, g));
        CHECK(w.lines() == 3);
        CHECK(w.close());
        CHECK(w.close()); // idempotent
        CHECK(!w.isOpen());
        CHECK(!w.write(3, g)); // closed
    }
    {
        const std::string s = ReadFile(path);
        char l0[512];
        const int n0 = oracle::FormatHashLine(l0, sizeof l0, 0, SampleGroups());
        CHECK(n0 > 0 && s.rfind(std::string(kMetaExpected) + std::string(l0, (size_t) n0), 0) == 0);
        CHECK(s.size() > 9 && s.substr(s.size() - 6) == "END 3\n");
        CHECK(std::count(s.begin(), s.end(), '\n') == 5 + 3 + 1); // FASE 1.6 D1: five header lines
    }
    // FASE 1.6.4: the dump's `#hashline` is the very line the writer wrote last.
    {
        const auto pl = TempPath("writer-lastline.mk64hash");
        oracle::HashLogWriter w;
        CHECK(w.open(pl.string(), MetaHeader()));
        CHECK(std::string(w.lastLine()).empty());
        CHECK(w.write(0, SampleGroups()));
        char l0[512];
        const int n0 = oracle::FormatHashLine(l0, sizeof l0, 0, SampleGroups());
        CHECK(n0 > 0 && std::string(w.lastLine()) == std::string(l0, (size_t) n0));
        CHECK(w.close());
    }
    // A replay's log: the recording's identity on line 2, the replayer's on line 4.
    {
        const auto pr = TempPath("writer-replayer.mk64hash");
        oracle::Header live = MetaHeader();
        live.binaryHash = 0x9999999999999999ull;
        oracle::HashLogWriter w;
        CHECK(w.open(pr.string(), MetaHeader(), live));
        CHECK(w.close());
        const std::string s = ReadFile(pr);
        CHECK(Contains(s, " binaryHash=0x3333333333333333\n") && Contains(s, " writerBinaryHash=0x9999999999999999\n"));
    }
    // Zero iterations (immediate quit): the five header lines + END 0.
    {
        const auto p0 = TempPath("writer-empty.mk64hash");
        oracle::HashLogWriter w;
        CHECK(w.open(p0.string(), MetaHeader()));
        CHECK(w.close());
        CHECK(ReadFile(p0) == std::string(kMetaExpected) + "END 0\n");
    }
    // An aborted run (flush, no close) reads as truncated: complete lines, no END.
    {
        const auto pt = TempPath("writer-truncated.mk64hash");
        oracle::HashLogWriter w;
        CHECK(w.open(pt.string(), MetaHeader()));
        CHECK(w.write(0, SampleGroups()));
        CHECK(w.flush());
        const std::string s = ReadFile(pt);
        CHECK(!Contains(s, "END"));
        CHECK(s.size() > 0 && s.back() == '\n');
    }
    // Unwritable path: refused with the path in the message (Oracle_Abort prints it).
    {
        oracle::HashLogWriter w;
        const auto bad = std::filesystem::temp_directory_path() / "mk64-no-such-dir" / "x.mk64hash";
        CHECK(!w.open(bad.string(), MetaHeader()));
        CHECK(Contains(w.lastError, bad.string().c_str()));
        CHECK(!w.isOpen());
    }
}

namespace {

oracle::ModListInput SampleModList() {
    oracle::ModListInput in;
    in.modsInLoadOrder = { "mk64-assets", "extended-assets", "spaghettikart-core", "my-mod" };
    in.tracks = { { 0, "mk:mario_raceway" }, { 1, "mk:choco_mountain" }, { 2, "mk:bowsers_castle" } };
    in.actors = { { 0, "mk:banana" }, { 1, "mk:green_shell" } };
    in.items = { { 0, "mk:mushroom" } };
    return in;
}

} // namespace

static void test_mod_list_hash() {
    const uint64_t base = oracle::HashModList(SampleModList());
    // FASE 1.4b.5 known answer, computed independently (implement/fase-1-artifacts/1.4b/kat.py: python3 FNV-1a-64 over
    // the documented layout) — pins the formula itself (tower mutant T07, sort by name only, survived 1.4's property
    // tests).
    CHECK(base == 0x137c2a11f7c131f4ull);
    // The registries' iteration order (unordered_map) is NOT identity: any insertion order gives the same value.
    {
        oracle::ModListInput in = SampleModList();
        std::reverse(in.tracks.begin(), in.tracks.end());
        std::reverse(in.actors.begin(), in.actors.end());
        CHECK(oracle::HashModList(in) == base);
    }
    // The ids ARE identity (mCounter++ in registration order, T3 P13).
    {
        oracle::ModListInput in = SampleModList();
        std::swap(in.tracks[0].id, in.tracks[1].id);
        CHECK(oracle::HashModList(in) != base);
    }
    // …even when every id moves by the same amount and the order is unchanged (an extra registration earlier on).
    {
        oracle::ModListInput in = SampleModList();
        for (oracle::RegistryEntry& e : in.tracks) {
            e.id += 10;
        }
        CHECK(oracle::HashModList(in) != base);
    }
    // The mod load order IS identity (later archives override earlier ones, T3 P14).
    {
        oracle::ModListInput in = SampleModList();
        std::swap(in.modsInLoadOrder[2], in.modsInLoadOrder[3]);
        CHECK(oracle::HashModList(in) != base);
    }
    {
        oracle::ModListInput in = SampleModList();
        in.items.push_back({ 1, "mod:extra_item" });
        CHECK(oracle::HashModList(in) != base);
    }
    // An entry moved between registries changes the value (each registry is length-prefixed).
    {
        oracle::ModListInput in = SampleModList();
        in.items.push_back(in.actors.back());
        in.actors.pop_back();
        CHECK(oracle::HashModList(in) != base);
    }
    // "Nothing loaded" is a real value, not the 1.3 placeholder 0.
    CHECK(oracle::HashModList(oracle::ModListInput{}) != 0);
    CHECK(oracle::HashModList(oracle::ModListInput{}) == oracle::HashModList(oracle::ModListInput{}));
}

static void test_config_hash() {
    const oracle::CVarSpec specs[2] = { { "gA", oracle::CVarKind::Integer, 0 }, { "gB", oracle::CVarKind::Float, 1.5f } };
    auto hash = [&](int32_t a, float b) {
        const oracle::CVarValue v[2] = { { a, 0.0f }, { 0, b } };
        return oracle::HashConfig(specs, v, 2);
    };
    const uint64_t base = hash(3, 1.5f);
    // FASE 1.4b.5 known answer, computed independently (1.4b/kat.py) — pins the byte layout (tower mutant T06, the
    // name's terminator dropped, survived 1.4's property tests).
    CHECK(base == 0x74d43566c974f4c2ull);
    CHECK(hash(3, 1.5f) == base);
    CHECK(hash(4, 1.5f) != base);
    CHECK(hash(3, 0.0f) != hash(3, -0.0f)); // floats by bit pattern
    {
        const oracle::CVarSpec renamed[2] = { { "gC", oracle::CVarKind::Integer, 0 }, specs[1] };
        const oracle::CVarValue v[2] = { { 3, 0.0f }, { 0, 1.5f } };
        CHECK(oracle::HashConfig(renamed, v, 2) != base); // the name is part of the input
    }

    // The table itself: unique, disjoint from the exclusions, and it covers the FASE's list (T3 P11 + gSkipIntro /
    // gEnableDebugMode).
    std::set<std::string> sim;
    for (const oracle::CVarSpec& s : oracle::kSimCVars) {
        CHECK(sim.insert(s.name).second);
    }
    std::set<std::string> excluded;
    for (const oracle::CVarExclusion& e : oracle::kExcludedCVars) {
        CHECK(excluded.insert(e.name).second);
        CHECK(sim.count(e.name) == 0);
        CHECK(e.reason != nullptr && std::strlen(e.reason) > 0);
    }
    const char* required[] = { "gCustomCC",       "gHarderCPU",        "gDisableRubberbanding", "gEnableMoonJump",
                               "gNoWallColision", "gShellsShootStraight", "gDisableItemboxes",  "gAllBombKartsChase",
                               "gGoFish",         "gEnableCustomCC",   "gSkipIntro",            "gEnableDebugMode" };
    for (const char* r : required) {
        CHECK(sim.count(r) == 1);
    }
    for (const oracle::CVarSpec& s : oracle::kSimCVars) {
        if (std::string(s.name) == "gCustomCC") {
            CHECK(s.kind == oracle::CVarKind::Float && s.defaultValue == 150.0f);
        }
    }
}

#ifndef ORACLE_SOURCE_DIR
#error "ORACLE_SOURCE_DIR must point at the fork's src/ (tests/oracle/CMakeLists.txt)"
#endif

namespace {

struct CVarRead {
    std::string name;
    std::string accessor; // Integer / Float / String / Color / …
    std::string defaultText;
    std::string where;
};

// Every `CVarGet<Accessor>("<literal>", <default>)` in src/ (src/port/ui excluded, like the FASE sweep).
std::vector<CVarRead> ScanCVarReads(size_t& filesScanned) {
    std::vector<CVarRead> out;
    filesScanned = 0;
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(ORACLE_SOURCE_DIR, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file()) {
            continue;
        }
        const std::string path = it->path().generic_string();
        const std::string ext = it->path().extension().string();
        if (path.find("/port/ui/") != std::string::npos || (ext != ".c" && ext != ".cpp" && ext != ".h" && ext != ".hpp")) {
            continue;
        }
        filesScanned++;
        const std::string s = ReadFile(it->path());
        for (size_t p = s.find("CVarGet"); p != std::string::npos; p = s.find("CVarGet", p + 1)) {
            size_t q = p + 7;
            while (q < s.size() && std::isalpha((unsigned char) s[q])) {
                q++;
            }
            if (q + 1 >= s.size() || s[q] != '(' || s[q + 1] != '"') {
                continue; // not a call with a literal name (e.g. CVarGetInteger(CVAR_IMGUI_CONTROLLER_NAV, 0))
            }
            const size_t nameEnd = s.find('"', q + 2);
            const size_t close = s.find(')', nameEnd);
            if (nameEnd == std::string::npos || close == std::string::npos) {
                continue;
            }
            CVarRead r;
            r.accessor = s.substr(p + 7, q - (p + 7));
            r.name = s.substr(q + 2, nameEnd - (q + 2));
            std::string d = s.substr(nameEnd + 1, close - (nameEnd + 1));
            const size_t comma = d.find(',');
            d = comma == std::string::npos ? "" : d.substr(comma + 1);
            d.erase(0, d.find_first_not_of(" \t\n"));
            d.erase(d.find_last_not_of(" \t\n") + 1);
            r.defaultText = d;
            const long line = (long) std::count(s.begin(), s.begin() + (long) p, '\n') + 1;
            r.where = path.substr(path.find("/src/") + 1) + ":" + std::to_string(line);
            out.push_back(r);
        }
    }
    return out;
}

bool DefaultMatches(const std::string& text, float want) {
    if (text == "false") {
        return want == 0.0f;
    }
    if (text == "true") {
        return want == 1.0f;
    }
    char* end = nullptr;
    const float v = std::strtof(text.c_str(), &end);
    if (end == text.c_str() || (*end != '\0' && !((*end == 'f' || *end == 'F') && end[1] == '\0'))) {
        return false;
    }
    return v == want;
}

} // namespace

// The classification in OracleIdentityHash.h stays complete as the code changes: a new CVar read anywhere in src/ fails
// here until it is classified sim (hashed) or excluded (with a reason); a classified name nobody reads any more fails too.
static void test_cvar_sweep() {
    size_t files = 0;
    const std::vector<CVarRead> reads = ScanCVarReads(files);
    // Positive control: the scan can see (measured 2026-10-25: 159 literal reads, 62 names, in src/ at netplay 98d07383f).
    CHECK(files > 500);
    CHECK(reads.size() > 100);
    std::set<std::string> seen;
    for (const CVarRead& r : reads) {
        seen.insert(r.name);
    }
    CHECK(seen.count("gHarderCPU") == 1 && seen.count("gNoCulling") == 1);

    for (const CVarRead& r : reads) {
        const oracle::CVarSpec* spec = nullptr;
        for (const oracle::CVarSpec& s : oracle::kSimCVars) {
            if (r.name == s.name) {
                spec = &s;
            }
        }
        bool isExcluded = false;
        for (const oracle::CVarExclusion& e : oracle::kExcludedCVars) {
            isExcluded = isExcluded || r.name == e.name;
        }
        if (spec == nullptr && !isExcluded) {
            std::fprintf(stderr, "  unclassified CVar %s (%s)\n", r.name.c_str(), r.where.c_str());
        }
        CHECK(spec != nullptr || isExcluded);
        if (spec != nullptr) {
            // The hash reads it the way the game does: same accessor, same default at EVERY call site (that equality is
            // what makes "unset" and "set to the default" indistinguishable to the game, so isSet need not be hashed).
            const char* want = spec->kind == oracle::CVarKind::Float ? "Float" : "Integer";
            const bool ok = r.accessor == want && DefaultMatches(r.defaultText, spec->defaultValue);
            if (!ok) {
                std::fprintf(stderr, "  %s read as CVarGet%s(…, %s) at %s\n", r.name.c_str(), r.accessor.c_str(),
                             r.defaultText.c_str(), r.where.c_str());
            }
            CHECK(ok);
        }
    }
    for (const oracle::CVarSpec& s : oracle::kSimCVars) {
        if (seen.count(s.name) == 0) {
            std::fprintf(stderr, "  stale sim CVar %s (no reader in src/)\n", s.name);
        }
        CHECK(seen.count(s.name) == 1);
    }
    for (const oracle::CVarExclusion& e : oracle::kExcludedCVars) {
        CHECK(seen.count(e.name) == 1);
    }
}

static void test_cli_probe_flags() {
    OracleConfig cfg;
    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-straddle" }, cfg) == -1 && cfg.probeStraddle);
    CHECK(!cfg.probeAudioSerial && !cfg.probeSelftest);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-straddle", "--oracle-probe-audio-serial" }, cfg) == -1 &&
          cfg.probeStraddle && cfg.probeAudioSerial);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-audio-serial" }, cfg) == -1 && cfg.probeAudioSerial);
    // The selftest flips gRandomSeed16 around the re-hash: never in a recording (FASE 1.4.5), and it needs the straddle.
    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-straddle", "--oracle-probe-selftest" }, cfg) == 2);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-straddle", "--oracle-probe-selftest" }, cfg) == -1 &&
          cfg.probeStraddle && cfg.probeSelftest);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-selftest" }, cfg) == 2);
    // A probe with the oracle off would silently do nothing.
    CHECK(Parse({ "--oracle-probe-straddle" }, cfg) == 2);
    CHECK(Parse({ "--oracle-probe-audio-serial" }, cfg) == 2);
    CHECK(Parse({ "--oracle-probe-selftest" }, cfg) == 2);
    // Flags take no value: the next token is parsed on its own.
    CHECK(Parse({ "--oracle-probe-straddle", "--oracle-record", "x" }, cfg) == -1 && cfg.probeStraddle &&
          cfg.mode == OracleMode::Record);
    // A probe next to a no-window mode is refused, never silently ignored (same rule as 1.3's review fix 6), including
    // 1.3's --oracle-probe-tick-at.
    const auto rec = TempPath("cli-probe-info.mk64rec");
    CHECK(WriteSample(rec, 2, false, true));
    CHECK(Parse({ "--oracle-info", rec.string() }, cfg) == 0); // control: the info itself is fine
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-probe-straddle" }, cfg) == 2);
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-probe-audio-serial" }, cfg) == 2);
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-probe-tick-at", "5" }, cfg) == 2);
    CHECK(Parse({ "--oracle-verify", "a", "b", "--oracle-probe-straddle" }, cfg) == 2);
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.5 — replay mode. Written before OracleReplay.cpp / OracleArchiveHash.cpp (RED first).

namespace {

// Mirrors OSContPad's field NAMES, not its layout: ApplyRecordedPads is a template, so the test proves "only the five named
// fields are written" without pulling libultraship into this target.
struct FakePad {
    uint16_t button;
    int8_t stick_x, stick_y;
    uint8_t err_no;
    float gyro_x, gyro_y;
    int8_t right_stick_x, right_stick_y;
};

oracle::Header BaseHeader() {
    oracle::Header h{};
    std::snprintf(h.buildVersion, sizeof h.buildVersion, "1.0.0");
    std::snprintf(h.compiler, sizeof h.compiler, "clang 17.0.0");
    std::snprintf(h.buildType, sizeof h.buildType, "Release");
    std::snprintf(h.platform, sizeof h.platform, "macos-arm64");
    h.gameArchiveHash = 0x11;
    h.portArchiveHash = 0x22;
    h.binaryHash = 0x33;
    h.modListHash = 0x44;
    h.configHash = 0x55;
    h.tickLogic = 2;
    h.fpWord = 0x1F80;
    h.skipIntro = 3;
    h.seed = 0x1234;
    return h;
}

// One refusal field each, in the order the user sees them: toolchain identity, then archives and simulation parameters.
struct RefusalCase {
    const char* field;
    void (*mutate)(oracle::Header&);
};
const RefusalCase kRefusalCases[] = {
    { "compiler", [](oracle::Header& h) { std::snprintf(h.compiler, sizeof h.compiler, "clang 18.0.0"); } },
    { "buildType", [](oracle::Header& h) { std::snprintf(h.buildType, sizeof h.buildType, "Debug"); } },
    { "platform", [](oracle::Header& h) { std::snprintf(h.platform, sizeof h.platform, "windows-x64"); } },
    { "gameArchiveHash", [](oracle::Header& h) { h.gameArchiveHash = 0x99; } },
    { "portArchiveHash", [](oracle::Header& h) { h.portArchiveHash = 0x99; } },
    { "tickLogic", [](oracle::Header& h) { h.tickLogic = 3; } },
    { "fpWord", [](oracle::Header& h) { h.fpWord = 0x9F80; } },
    { "configHash", [](oracle::Header& h) { h.configHash = 0x99; } },
    { "modListHash", [](oracle::Header& h) { h.modListHash = 0x99; } },
    { "skipIntro", [](oracle::Header& h) { h.skipIntro = 0; } },
};

} // namespace

static void test_replay_compat() {
    const oracle::Header live = BaseHeader();
    {
        const oracle::Compat c = oracle::CheckCompatible(BaseHeader(), live);
        CHECK(c.ok && c.field.empty() && c.notes.empty() && !c.archivesUnchecked);
    }
    // The TODO's named case: the recording came from a session that was not pinned at 2.
    {
        oracle::Header rec = BaseHeader();
        rec.tickLogic = 3;
        const oracle::Compat c = oracle::CheckCompatible(rec, live);
        CHECK(!c.ok && c.field == "tickLogic" && c.recorded == "0x0000000000000003" && c.live == "0x0000000000000002");
    }
    // Every refusal field is named on its own (one mutation per field, nothing else differs).
    for (const RefusalCase& rc : kRefusalCases) {
        oracle::Header rec = BaseHeader();
        rc.mutate(rec);
        const oracle::Compat c = oracle::CheckCompatible(rec, live);
        if (c.ok || c.field != rc.field) {
            std::fprintf(stderr, "  refusal case %s: ok=%d field=%s\n", rc.field, c.ok ? 1 : 0, c.field.c_str());
        }
        CHECK(!c.ok && c.field == rc.field);
    }
    // A string field reports both values as text.
    {
        oracle::Header rec = BaseHeader();
        std::snprintf(rec.buildType, sizeof rec.buildType, "Debug");
        const oracle::Compat c = oracle::CheckCompatible(rec, live);
        CHECK(c.field == "buildType" && c.recorded == "Debug" && c.live == "Release");
    }
    // Order: with fields k..end all differing, field k is named — the whole user-visible order, and the first refusal wins.
    for (size_t k = 0; k < std::size(kRefusalCases); k++) {
        oracle::Header rec = BaseHeader();
        for (size_t j = k; j < std::size(kRefusalCases); j++) {
            kRefusalCases[j].mutate(rec);
        }
        CHECK(oracle::CheckCompatible(rec, live).field == kRefusalCases[k].field);
    }
    // The seed is NOT compared: FASE 1.7 writes gRandomSeed16 = header.seed.
    {
        oracle::Header rec = BaseHeader();
        rec.seed = 0x4321;
        const oracle::Compat c = oracle::CheckCompatible(rec, live);
        CHECK(c.ok && c.notes.empty());
    }
    // buildVersion (git describe) and binaryHash (every rebuild) are informational: a LATER commit's binary replaying the
    // committed baseline is accepted, with one note each.
    {
        oracle::Header rec = BaseHeader();
        std::snprintf(rec.buildVersion, sizeof rec.buildVersion, "base-5073d2e-7-gabc1234");
        rec.binaryHash = 0x99;
        const oracle::Compat c = oracle::CheckCompatible(rec, live);
        CHECK(c.ok && c.notes.size() == 2);
        CHECK(c.notes.size() == 2 && Contains(c.notes[0], "buildVersion") && Contains(c.notes[0], "base-5073d2e-7-gabc1234") &&
              Contains(c.notes[1], "binaryHash"));
        rec = BaseHeader();
        rec.binaryHash = 0x99;
        CHECK(oracle::CheckCompatible(rec, live).notes.size() == 1);
    }
    // Equal zero archive hashes prove nothing: accepted, flagged unchecked (either archive).
    {
        oracle::Header rec = BaseHeader(), lv = BaseHeader();
        rec.gameArchiveHash = lv.gameArchiveHash = 0;
        const oracle::Compat c = oracle::CheckCompatible(rec, lv);
        CHECK(c.ok && c.archivesUnchecked);
        rec = BaseHeader();
        lv = BaseHeader();
        rec.portArchiveHash = lv.portArchiveHash = 0;
        CHECK(oracle::CheckCompatible(rec, lv).ok && oracle::CheckCompatible(rec, lv).archivesUnchecked);
        // …but a zero against a real hash is a difference, not "unchecked".
        rec = BaseHeader();
        rec.gameArchiveHash = 0;
        const oracle::Compat d = oracle::CheckCompatible(rec, live);
        CHECK(!d.ok && d.field == "gameArchiveHash" && !d.archivesUnchecked);
    }
    // Fixed char[] fields: a field filled to its full size has no NUL (strnlen-bounded), and bytes after a NUL are not text.
    {
        oracle::Header rec = BaseHeader(), lv = BaseHeader();
        std::memset(rec.compiler, 'x', sizeof rec.compiler);
        std::memset(lv.compiler, 'x', sizeof lv.compiler);
        CHECK(oracle::CheckCompatible(rec, lv).ok);
        lv.compiler[sizeof lv.compiler - 1] = 'y';
        const oracle::Compat c = oracle::CheckCompatible(rec, lv);
        CHECK(!c.ok && c.field == "compiler" && c.recorded.size() == sizeof rec.compiler);
        rec = BaseHeader();
        std::memcpy(rec.platform + 12, "junk", 4); // after "macos-arm64\0"
        CHECK(oracle::CheckCompatible(rec, live).ok);
    }
}

static void test_replay_cursor() {
    oracle::Recording r;
    const oracle::PadsRecord* p = nullptr;
    uint32_t got = 0;
    {
        oracle::ReplayCursor c(r); // empty recording: End at iteration 0
        CHECK(c.next(0, &p, &got) == oracle::Step::End && c.fed() == 0);
    }
    for (uint32_t i = 0; i < 3; i++) {
        r.pads.push_back({ oracle::kRecPads, i, {} });
    }
    {
        oracle::ReplayCursor c(r);
        for (uint32_t i = 0; i < 3; i++) {
            p = nullptr;
            CHECK(c.next(i, &p, &got) == oracle::Step::Feed && p != nullptr && p->iteration == i);
        }
        CHECK(c.next(3, &p, &got) == oracle::Step::End && c.fed() == 3);
        CHECK(c.next(4, &p, &got) == oracle::Step::End && c.fed() == 3); // stays at End
    }
    r.pads[1].iteration = 5; // a hole in the file
    {
        oracle::ReplayCursor c(r);
        CHECK(c.next(0, &p, &got) == oracle::Step::Feed);
        got = 0;
        CHECK(c.next(1, &p, &got) == oracle::Step::Misaligned && got == 5);
        got = 0;
        CHECK(c.next(1, &p, &got) == oracle::Step::Misaligned && got == 5 && c.fed() == 1); // never skips past it
    }
    r.pads[1].iteration = 0; // a repeated iteration
    {
        oracle::ReplayCursor c(r);
        CHECK(c.next(0, &p, &got) == oracle::Step::Feed);
        CHECK(c.next(1, &p, &got) == oracle::Step::Misaligned && got == 0);
    }
}

static void test_apply_pads_keeps_gyro() {
    oracle::PadsRecord r{ oracle::kRecPads, 0, {} };
    r.pads[1] = { 0x8004, -12, 77, 5, -6 };
    r.pads[3] = { 0x0001, 1, 2, 3, 4 };
    FakePad live[4] = {};
    for (FakePad& f : live) {
        f.button = 0xFFFF; // a live controller held during the replay: overwrite, never OR
        f.stick_x = 100;
        f.right_stick_y = 100;
    }
    live[1].gyro_x = 1.5f;
    live[1].gyro_y = -2.5f;
    live[1].err_no = 9;
    oracle::ApplyRecordedPads(r, live);
    CHECK(live[1].button == 0x8004 && live[1].stick_x == -12 && live[1].stick_y == 77 && live[1].right_stick_x == 5 &&
          live[1].right_stick_y == -6);
    // Untouched by design; 0x8004 keeps bit 0x4 (C-down), so update_controller's Z_TRIG alias still happens later.
    CHECK(live[1].gyro_x == 1.5f && live[1].gyro_y == -2.5f && live[1].err_no == 9);
    CHECK(live[0].button == 0 && live[0].stick_x == 0 && live[0].right_stick_y == 0); // every slot, slot 0 included
    CHECK(live[3].button == 0x0001 && live[3].stick_x == 1 && live[3].stick_y == 2 && live[3].right_stick_x == 3 &&
          live[3].right_stick_y == 4);
}

static void test_replay_hash_log_path() {
    const auto rec = TempPath("replay-path.mk64rec");
    CHECK(WriteSample(rec, 2, false, true));
    const std::string recPath = rec.string();
    const std::string def = recPath + ".mk64hash";
    std::error_code ec;
    std::filesystem::remove(def, ec);
    CHECK(oracle::CheckReplayHashLogPath(recPath, def, true).empty()); // the default does not exist yet
    { std::ofstream(def) << "MK64HASH 1\n"; }                           // the recording run's log
    const std::string why = oracle::CheckReplayHashLogPath(recPath, def, true);
    CHECK(Contains(why, "already exists") && Contains(why, "--oracle-hash-log"));
    CHECK(oracle::CheckReplayHashLogPath(recPath, def, false).empty()); // an explicit --oracle-hash-log always wins
    // …except onto the recording itself (it was just loaded; the log would truncate it), by any spelling.
    CHECK(Contains(oracle::CheckReplayHashLogPath(recPath, recPath, false), "recording"));
    const std::string other = (rec.parent_path() / "." / rec.filename()).string();
    CHECK(other != recPath && Contains(oracle::CheckReplayHashLogPath(recPath, other, false), "recording"));
    CHECK(oracle::CheckReplayHashLogPath(recPath, TempPath("replay-path.out.mk64hash").string(), false).empty());
    // The parser says whether the path was defaulted.
    OracleConfig cfg;
    CHECK(Parse({ "--oracle-replay", "r.mk64rec" }, cfg) == -1 && cfg.hashLogDefaulted);
    CHECK(Parse({ "--oracle-replay", "r.mk64rec", "--oracle-hash-log", "r.mk64rec.mk64hash" }, cfg) == -1 &&
          !cfg.hashLogDefaulted && cfg.hashLogPath == "r.mk64rec.mk64hash");
    CHECK(Parse({}, cfg) == -1 && !cfg.hashLogDefaulted);
}

namespace {

// Independent of the code under test: a bitwise CRC-32 (IEEE, reflected 0xEDB88320) and a minimal zip writer (stored
// entries), so the archives below are real zips whose only difference is the one each case names.
uint32_t TestCrc32(const std::string& s) {
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : s) {
        c ^= b;
        for (int k = 0; k < 8; k++) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

struct ZipEntry {
    std::string name, data;
    bool deflated = false;           // method 8 with a compressed size != the real size (the parser never inflates)
    std::string extra, comment = ""; // per-entry extra field and comment (central directory)
};

void Le(std::string& out, uint64_t v, int n) {
    for (int i = 0; i < n; i++) {
        out.push_back((char) (uint8_t) (v >> (8 * i)));
    }
}

// dosTime/dosDate stamp every entry (local header and central directory), like the packer's pack time.
std::string MakeZip(const std::vector<ZipEntry>& entries, uint16_t dosTime, uint16_t dosDate, const std::string& comment = "",
                    int64_t totalOverride = -1) {
    std::string out, cd;
    for (const ZipEntry& e : entries) {
        const uint32_t crc = TestCrc32(e.data);
        const uint32_t offset = (uint32_t) out.size();
        // A "deflated" entry stores a payload of another length: only the compressed size moves, never the content.
        const std::string payload = e.deflated ? std::string(e.data.size() + 3, 'c') : e.data;
        const uint16_t method = e.deflated ? 8 : 0;
        Le(out, 0x04034b50, 4);
        Le(out, 20, 2);
        Le(out, 0, 2);
        Le(out, method, 2);
        Le(out, dosTime, 2);
        Le(out, dosDate, 2);
        Le(out, crc, 4);
        Le(out, payload.size(), 4);
        Le(out, e.data.size(), 4);
        Le(out, e.name.size(), 2);
        Le(out, 0, 2);
        out += e.name;
        out += payload;
        Le(cd, 0x02014b50, 4);
        Le(cd, 20, 2);
        Le(cd, 20, 2);
        Le(cd, 0, 2);
        Le(cd, method, 2);
        Le(cd, dosTime, 2);
        Le(cd, dosDate, 2);
        Le(cd, crc, 4);
        Le(cd, payload.size(), 4);
        Le(cd, e.data.size(), 4);
        Le(cd, e.name.size(), 2);
        Le(cd, e.extra.size(), 2);
        Le(cd, e.comment.size(), 2);
        Le(cd, 0, 2);
        Le(cd, 0, 2);
        Le(cd, 0, 4);
        Le(cd, offset, 4);
        cd += e.name;
        cd += e.extra;
        cd += e.comment;
    }
    const uint32_t cdOffset = (uint32_t) out.size();
    out += cd;
    const uint64_t total = totalOverride >= 0 ? (uint64_t) totalOverride : entries.size();
    Le(out, 0x06054b50, 4);
    Le(out, 0, 2);
    Le(out, 0, 2);
    Le(out, total, 2);
    Le(out, total, 2);
    Le(out, cd.size(), 4);
    Le(out, cdOffset, 4);
    Le(out, comment.size(), 2);
    out += comment;
    return out;
}

std::filesystem::path WriteFile(const char* name, const std::string& bytes) {
    const auto p = TempPath(name);
    std::ofstream(p, std::ios::binary).write(bytes.data(), (std::streamsize) bytes.size());
    return p;
}

uint64_t RawFnv(const std::string& s) {
    oracle::Hasher h;
    h.bytes(s.data(), s.size());
    return h.value();
}

} // namespace

static void test_zip_content_hash() {
    const std::vector<ZipEntry> base = { { "a.bin", "hello" }, { "dir/b.bin", "world" } };
    const std::string zA = MakeZip(base, 0x6000, 0x5B5A);
    const std::string zStamp = MakeZip(base, 0x7421, 0x5B5B); // the same content packed at another time
    CHECK(zA.size() == zStamp.size() && RawFnv(zA) != RawFnv(zStamp)); // control: the raw bytes DO differ
    const oracle::ZipContent a = oracle::HashZipContent(WriteFile("zip-a.o2r", zA).string());
    const oracle::ZipContent stamp = oracle::HashZipContent(WriteFile("zip-stamp.o2r", zStamp).string());
    CHECK(a.error.empty() && a.entries == 2 && a.hash != 0);
    // Known answer, computed independently (python3: zlib.crc32 + struct.pack('<I…') over the canonical form documented in
    // OracleArchiveHash.h) — pins the formula, not only its properties.
    CHECK(a.hash == 0xeb69cd7d23b5e055ull);
    CHECK(stamp.error.empty() && stamp.hash == a.hash); // timestamps are not content
    // One entry's bytes change → its CRC changes → a different hash.
    const oracle::ZipContent bytes =
        oracle::HashZipContent(WriteFile("zip-bytes.o2r", MakeZip({ { "a.bin", "hello" }, { "dir/b.bin", "worle" } }, 0x6000, 0x5B5A)).string());
    CHECK(bytes.error.empty() && bytes.hash != a.hash);
    // A renamed entry → different.
    const oracle::ZipContent renamed =
        oracle::HashZipContent(WriteFile("zip-renamed.o2r", MakeZip({ { "c.bin", "hello" }, { "dir/b.bin", "world" } }, 0x6000, 0x5B5A)).string());
    CHECK(renamed.error.empty() && renamed.hash != a.hash);
    // Names and contents stay paired: swapping the two contents is a different archive.
    const oracle::ZipContent swapped =
        oracle::HashZipContent(WriteFile("zip-swapped.o2r", MakeZip({ { "a.bin", "world" }, { "dir/b.bin", "hello" } }, 0x6000, 0x5B5A)).string());
    CHECK(swapped.error.empty() && swapped.hash != a.hash);
    // Entry order in the file is not content (the packer may walk directories in any order).
    const oracle::ZipContent reversed =
        oracle::HashZipContent(WriteFile("zip-reversed.o2r", MakeZip({ base[1], base[0] }, 0x6000, 0x5B5A)).string());
    CHECK(reversed.error.empty() && reversed.hash == a.hash);
    // An archive comment is found behind (the end record is searched backwards) and is not content.
    const oracle::ZipContent commented =
        oracle::HashZipContent(WriteFile("zip-comment.o2r", MakeZip(base, 0x6000, 0x5B5A, "packed by test")).string());
    CHECK(commented.error.empty() && commented.hash == a.hash);
    // Compression is not content: the real packer deflates every entry (369/369), and a zlib version or level change moves
    // only the compressed size — the uncompressed size is what is hashed.
    {
        const std::vector<ZipEntry> deflated = { { "a.bin", "hello", true }, { "dir/b.bin", "world", true } };
        const oracle::ZipContent d = oracle::HashZipContent(WriteFile("zip-deflated.o2r", MakeZip(deflated, 0x6000, 0x5B5A)).string());
        CHECK(d.error.empty() && d.hash == a.hash);
    }
    // Per-entry extra fields and comments are skipped by their declared lengths, and are not content.
    {
        const std::vector<ZipEntry> extras = { { "a.bin", "hello", false, std::string("\x55\x54\x05\x00\x01\x00\x00\x00\x00", 9), "c1" },
                                               { "dir/b.bin", "world", false, "", "second entry comment" } };
        const oracle::ZipContent x = oracle::HashZipContent(WriteFile("zip-extras.o2r", MakeZip(extras, 0x6000, 0x5B5A)).string());
        CHECK(x.error.empty() && x.entries == 2 && x.hash == a.hash);
    }
    // An empty archive is valid and distinct from a failure (0).
    const oracle::ZipContent empty = oracle::HashZipContent(WriteFile("zip-empty.o2r", MakeZip({}, 0, 0)).string());
    CHECK(empty.error.empty() && empty.entries == 0 && empty.hash == 0x4d25767f9dce13f5ull); // FNV of U32(0)
    // Failures → hash 0 and the reason of THAT check (each case is caught where it should be, not by a later check that
    // happens to see the same corruption), never a crash or an out-of-bounds read.
    auto fails = [](const oracle::ZipContent& z, const char* why) {
        if (z.hash != 0 || !Contains(z.error, why)) {
            std::fprintf(stderr, "  zip failure case: hash=0x%016llx error=\"%s\" (want \"%s\")\n", (unsigned long long) z.hash,
                         z.error.c_str(), why);
        }
        return z.hash == 0 && Contains(z.error, why);
    };
    CHECK(fails(oracle::HashZipContent((std::filesystem::temp_directory_path() / "mk64-no-such-dir" / "x.o2r").string()), "cannot open"));
    CHECK(fails(oracle::HashZipContent(WriteFile("zip-not.o2r", std::string(100, 'z')).string()), "not a zip"));
    CHECK(fails(oracle::HashZipContent(WriteFile("zip-short.o2r", "PK").string()), "too short"));
    CHECK(fails(oracle::HashZipContent(WriteFile("zip-cut.o2r", zA.substr(0, zA.size() - 10)).string()), "not a zip"));
    CHECK(fails(oracle::HashZipContent(WriteFile("zip-count.o2r", MakeZip(base, 0x6000, 0x5B5A, "", 3)).string()), "truncated or malformed"));
    CHECK(fails(oracle::HashZipContent(WriteFile("zip-count-low.o2r", MakeZip(base, 0x6000, 0x5B5A, "", 1)).string()), "more than"));
    CHECK(fails(oracle::HashZipContent(WriteFile("zip-zip64.o2r", MakeZip(base, 0x6000, 0x5B5A, "", 0xFFFF)).string()), "ZIP64"));
    {
        std::string bad = zA; // the second central-directory entry claims a 0xFFFF-byte name
        const size_t cd2 = bad.rfind(std::string("\x50\x4b\x01\x02", 4));
        CHECK(cd2 != std::string::npos);
        if (cd2 != std::string::npos) {
            bad[cd2 + 28] = (char) 0xFF;
            bad[cd2 + 29] = (char) 0xFF;
        }
        CHECK(fails(oracle::HashZipContent(WriteFile("zip-name-overrun.o2r", bad).string()), "runs past"));
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.4b — the coverage critic. The member list is re-derived FROM SOURCE TEXT (the class bodies of
// kCoverageHeaders), as test_cvar_sweep re-runs the CVar sweep; the compiler's record layouts are the second method
// (1.4b/inventory.py).

namespace {

struct SrcMember {
    std::string cls;
    std::string member;
    std::string where; // file:line
    bool isStatic;
};

struct SrcClass {
    std::string name;
    std::string where;
    std::vector<std::string> bases;
};

// Comments and the CONTENTS of string / char literals become spaces (newlines kept, so line numbers stay true), and so
// do preprocessor lines. Line comments end at the newline: `//[^\n]*`, never a dot-all `//.*` (that once ate a whole
// file).
std::string StripSource(const std::string& s) {
    std::string o = s;
    const size_t n = o.size();
    bool lineStart = true;
    size_t i = 0;
    while (i < n) {
        const char c = o[i];
        if (c == '/' && i + 1 < n && o[i + 1] == '/') {
            while (i < n && o[i] != '\n') {
                o[i++] = ' ';
            }
        } else if (c == '/' && i + 1 < n && o[i + 1] == '*') {
            o[i] = o[i + 1] = ' ';
            i += 2;
            while (i < n && !(o[i] == '*' && i + 1 < n && o[i + 1] == '/')) {
                if (o[i] != '\n') {
                    o[i] = ' ';
                }
                i++;
            }
            if (i + 1 < n) {
                o[i] = o[i + 1] = ' ';
                i += 2;
            }
        } else if (c == '"' || c == '\'') {
            i++;
            while (i < n && o[i] != c && o[i] != '\n') {
                if (o[i] == '\\' && i + 1 < n) {
                    o[i++] = ' ';
                }
                o[i++] = ' ';
            }
            i++;
            lineStart = false;
            continue;
        } else if (c == '#' && lineStart) {
            while (i < n && o[i] != '\n') {
                if (o[i] == '\\' && i + 1 < n && o[i + 1] == '\n') {
                    o[i] = ' ';
                    i += 2;
                    continue;
                }
                o[i++] = ' ';
            }
        } else {
            if (c == '\n') {
                lineStart = true;
            } else if (c != ' ' && c != '\t' && c != '\r') {
                lineStart = false;
            }
            i++;
            continue;
        }
    }
    return o;
}

std::string Trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) {
        return "";
    }
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

bool IsIdentChar(char c) {
    return std::isalnum((unsigned char) c) || c == '_';
}

// Identifier tokens of a declaration (keywords included; `::`-qualified names split).
std::vector<std::string> Idents(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        if (IsIdentChar(s[i]) && !std::isdigit((unsigned char) s[i])) {
            size_t j = i;
            while (j < s.size() && IsIdentChar(s[j])) {
                j++;
            }
            out.push_back(s.substr(i, j - i));
            i = j;
        } else {
            i++;
        }
    }
    return out;
}

bool StartsWithWord(const std::string& s, const char* w) {
    const size_t n = std::strlen(w);
    return s.compare(0, n, w) == 0 && (s.size() == n || !IsIdentChar(s[n]));
}

size_t MatchingClose(const std::string& t, size_t open) { // t[open] is '{', '(' or '['
    const char o = t[open];
    const char c = o == '{' ? '}' : o == '(' ? ')' : ']';
    int depth = 0;
    for (size_t i = open; i < t.size(); i++) {
        if (t[i] == o) {
            depth++;
        } else if (t[i] == c && --depth == 0) {
            return i;
        }
    }
    return std::string::npos;
}

// Top-level split on `sep` outside () [] {} and template <>.
std::vector<std::string> SplitTop(const std::string& s, char sep) {
    std::vector<std::string> out;
    int paren = 0, angle = 0;
    std::string cur;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (c == '(' || c == '[' || c == '{') {
            paren++;
        } else if (c == ')' || c == ']' || c == '}') {
            paren--;
        } else if (c == '<' && i > 0 && (IsIdentChar(s[i - 1]) || s[i - 1] == ' ') && paren == 0) {
            angle++;
        } else if (c == '>' && angle > 0 && paren == 0) {
            angle--;
        }
        if (c == sep && paren == 0 && angle == 0) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

// Position of the first top-level occurrence of any char in `chars` (outside () [] {} and template <>), or npos.
size_t FindTop(const std::string& s, const char* chars) {
    int paren = 0, angle = 0;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (paren == 0 && angle == 0 && std::strchr(chars, c) != nullptr) {
            return i;
        }
        if (c == '(' || c == '[' || c == '{') {
            paren++;
        } else if (c == ')' || c == ']' || c == '}') {
            paren--;
        } else if (c == '<' && i > 0 && IsIdentChar(s[i - 1]) && paren == 0) {
            angle++;
        } else if (c == '>' && angle > 0 && paren == 0) {
            angle--;
        }
    }
    return std::string::npos;
}

// Leading object-like macros (EXTERN_C_START, ALIGNED8, …): ALL-CAPS words not followed by '(' are dropped.
std::string DropMacros(std::string h) {
    for (;;) {
        h = Trim(h);
        const std::vector<std::string> w = Idents(h);
        if (w.empty() || h.find(w[0]) != 0 || w[0].size() < 2 ||
            std::any_of(w[0].begin(), w[0].end(), [](char ch) { return std::islower((unsigned char) ch); })) {
            return h;
        }
        const std::string rest = Trim(h.substr(w[0].size()));
        if (!rest.empty() && rest[0] == '(') {
            return h;
        }
        h = rest;
    }
}

struct CoverageScan {
    std::vector<SrcClass> classes;
    std::vector<SrcMember> members;
    std::string file;
    const std::string* text = nullptr;

    std::string Where(size_t pos) const {
        return file + ":" + std::to_string((long) std::count(text->begin(), text->begin() + (long) pos, '\n') + 1);
    }

    // One data-member declaration statement (the brace bodies of nested types already cut out).
    void Declaration(const std::string& cls, std::string stmt, size_t pos) {
        stmt = DropMacros(stmt);
        for (const char* skip : { "using", "typedef", "friend", "template", "static_assert", "namespace" }) {
            if (StartsWithWord(stmt, skip)) {
                return;
            }
        }
        if (StartsWithWord(stmt, "enum") && stmt.find("{}") != std::string::npos) {
            return; // an enum definition (`enum MusicSeq Sequence;` without a body IS a member)
        }
        for (const std::string& w : Idents(stmt)) {
            if (w == "operator") {
                return; // operator==(…): its '=' would otherwise read as an initializer
            }
        }
        if (stmt.empty() || stmt == "{}") {
            return;
        }
        const std::string head = stmt.substr(0, FindTop(stmt, "={"));
        const std::vector<std::string> words = Idents(head);
        bool isStatic = false;
        for (const std::string& w : words) {
            isStatic = isStatic || w == "static";
        }
        if (isStatic) {
            // static constexpr / static const T: not state. But `static const char* tbl[]` IS mutable — the const binds
            // the pointee, so it only makes the object const when no '*' follows the last `const`.
            size_t lastConst = std::string::npos;
            for (const std::string& w : words) {
                if (w == "constexpr" || w == "consteval" || w == "constinit") {
                    return;
                }
            }
            for (size_t k = head.find("const"); k != std::string::npos; k = head.find("const", k + 5)) {
                if ((k == 0 || !IsIdentChar(head[k - 1])) && (k + 5 >= head.size() || !IsIdentChar(head[k + 5]))) {
                    lastConst = k;
                }
            }
            if (lastConst != std::string::npos && head.find('*', lastConst) == std::string::npos) {
                return;
            }
        }
        // A function declaration: a top-level '(' before any initializer ('=' or '{').
        const size_t paren = FindTop(stmt, "(");
        const size_t init = FindTop(stmt, "={");
        if (paren != std::string::npos && (init == std::string::npos || paren < init)) {
            return;
        }
        // A forward declaration (`class Foo;`, `struct Bar;`).
        if ((StartsWithWord(stmt, "class") || StartsWithWord(stmt, "struct")) && words.size() == 2) {
            return;
        }
        const std::vector<std::string> decls = SplitTop(init == std::string::npos ? stmt : stmt.substr(0, init), ',');
        for (std::string d : decls) {
            d = d.substr(0, FindTop(d, "={"));
            const size_t bracket = FindTop(d, "[");
            if (bracket != std::string::npos) {
                d = d.substr(0, bracket);
            }
            const size_t colon = d.rfind(':');
            const bool bitField = colon != std::string::npos && colon > 0 && d[colon - 1] != ':' &&
                                  (colon + 1 >= d.size() || d[colon + 1] != ':');
            if (bitField) {
                d = d.substr(0, colon); // bit-field width
            }
            const std::vector<std::string> ids = Idents(d);
            if (ids.empty()) {
                continue;
            }
            members.push_back(SrcMember{ cls, ids.back(), Where(pos), isStatic });
        }
    }

    // Scans [b, e) of the stripped text. `cls` is the enclosing class ("" at namespace / file scope).
    void Scope(size_t b, size_t e, const std::string& cls) {
        const std::string& t = *text;
        std::string stmt;
        size_t stmtPos = b;
        bool stmtIsType = false; // the statement defined a type: what follows its body are declarators
        bool stmtIsTypedef = false; // …or, after a typedef, the type's name (no member)
        std::string typeName;
        for (size_t i = b; i < e; i++) {
            const char c = t[i];
            if (stmt.empty() && std::isspace((unsigned char) c)) {
                stmtPos = i + 1;
                continue;
            }
            if (c == '{') {
                const size_t close = MatchingClose(t, i);
                if (close == std::string::npos || close > e) {
                    return;
                }
                const std::string head = DropMacros(stmt);
                if (StartsWithWord(head, "namespace") || StartsWithWord(head, "extern")) {
                    Scope(i + 1, close, cls);
                    stmt.clear();
                    i = close;
                    continue;
                }
                std::string h = head;
                if (StartsWithWord(h, "template")) {
                    const size_t gt = h.find('>');
                    h = gt == std::string::npos ? h : Trim(h.substr(gt + 1));
                }
                const bool isTypedef = StartsWithWord(h, "typedef");
                if (isTypedef) {
                    h = Trim(h.substr(7));
                }
                if (StartsWithWord(h, "class") || StartsWithWord(h, "struct") || StartsWithWord(h, "union")) {
                    // class|struct|union [alignas(..)] [Name] [final] [: bases]
                    const size_t colon = [&] {
                        for (size_t k = 0; k + 1 < h.size(); k++) {
                            if (h[k] == ':' && h[k + 1] != ':' && (k == 0 || h[k - 1] != ':')) {
                                return k;
                            }
                        }
                        return std::string::npos;
                    }();
                    std::vector<std::string> ids = Idents(colon == std::string::npos ? h : h.substr(0, colon));
                    ids.erase(std::remove_if(ids.begin(), ids.end(),
                                             [](const std::string& w) {
                                                 return w == "class" || w == "struct" || w == "union" || w == "final" ||
                                                        w == "alignas";
                                             }),
                              ids.end());
                    std::string name = ids.empty() ? "" : ids.back();
                    if (name.empty() && isTypedef) {
                        const size_t semi = t.find(';', close);
                        const std::vector<std::string> after = Idents(t.substr(close + 1, semi - close - 1));
                        name = after.empty() ? "" : after.front();
                    }
                    std::vector<std::string> bases;
                    if (colon != std::string::npos) {
                        for (const std::string& part : SplitTop(h.substr(colon + 1), ',')) {
                            std::string p = part.substr(0, part.find('<'));
                            const std::vector<std::string> pid = Idents(p);
                            if (!pid.empty()) {
                                bases.push_back(pid.back());
                            }
                        }
                    }
                    if (name.empty()) {
                        Scope(i + 1, close, cls); // anonymous struct/union: its members belong to the enclosing class
                        typeName.clear();
                    } else {
                        const std::string q = cls.empty() ? name : cls + "::" + name;
                        classes.push_back(SrcClass{ q, Where(i), bases });
                        Scope(i + 1, close, q);
                        typeName = q;
                    }
                    stmtIsType = !isTypedef;
                    stmtIsTypedef = isTypedef;
                    // What follows the body, up to ';', are declarators of the enclosing class (or the typedef name).
                    stmt = "{}";
                    i = close;
                    continue;
                }
                if (StartsWithWord(h, "enum")) {
                    stmt += "{}";
                    i = close;
                    continue;
                }
                // A function / constructor body (its head has a top-level '('): the statement ends at '}'.
                const size_t p = FindTop(head, "(");
                const size_t eq = FindTop(head, "=");
                if (p != std::string::npos && (eq == std::string::npos || p < eq)) {
                    stmt.clear();
                    stmtIsType = false;
                    i = close;
                    if (i + 1 < e && t[i + 1] == ';') {
                        i++;
                    }
                    continue;
                }
                stmt += "{}"; // a brace initializer of a data member
                i = close;
                continue;
            }
            if (c == ';') {
                if (!cls.empty() && !stmtIsTypedef) {
                    std::string s = Trim(stmt);
                    if (stmtIsType || s.rfind("{}", 0) == 0) {
                        s = Trim(s.substr(s.rfind("{}", 0) == 0 ? 2 : 0));
                        if (!s.empty() && !typeName.empty()) {
                            Declaration(cls, typeName + " " + s, stmtPos);
                        } else if (!s.empty()) {
                            Declaration(cls, "anon " + s, stmtPos);
                        }
                    } else {
                        Declaration(cls, s, stmtPos);
                    }
                }
                stmt.clear();
                stmtIsType = false;
                stmtIsTypedef = false;
                typeName.clear();
                continue;
            }
            if (c == ':' && !cls.empty()) {
                const std::string s = Trim(stmt);
                if ((s == "public" || s == "private" || s == "protected") && (i + 1 >= e || t[i + 1] != ':')) {
                    stmt.clear();
                    continue;
                }
            }
            if (c == '(') { // skip a parenthesised group whole: it can hold ';' (for), '{' (lambdas) and ':'
                const size_t close = MatchingClose(t, i);
                if (close == std::string::npos || close > e) {
                    return;
                }
                stmt += t.substr(i, close - i + 1);
                i = close;
                continue;
            }
            stmt += c;
        }
    }
};

// Every `static` variable outside a class body in a .cpp: file-scope and function-local (FASE 1.4b.1 b, the wider
// equivalent of `rg '\bstatic\b(?![^;{]*\bconst\b)[^;{(]*;'`: multi-line declarations and brace initializers included).
std::vector<SrcMember> ScanCppStatics(const std::string& raw, const std::string& file) {
    std::vector<SrcMember> out;
    const std::string t = StripSource(raw);
    CoverageScan probe;
    probe.file = file;
    probe.text = &t;
    for (size_t p = t.find("static"); p != std::string::npos; p = t.find("static", p + 6)) {
        if ((p > 0 && IsIdentChar(t[p - 1])) || (p + 6 < t.size() && IsIdentChar(t[p + 6]))) {
            continue; // static_cast, static_assert, …
        }
        if (p >= 2 && t[p - 1] == ':' && t[p - 2] == ':') {
            continue;
        }
        // The statement: up to the first top-level ';' — a '{' after '=' is an initializer; a '{' after a top-level '('
        // is a function body (a static function: not a variable).
        std::string stmt;
        size_t i = p;
        bool function = false;
        for (; i < t.size() && t[i] != ';'; i++) {
            if (t[i] == '(' || t[i] == '[') {
                const size_t close = MatchingClose(t, i);
                if (close == std::string::npos) {
                    break;
                }
                stmt += t.substr(i, close - i + 1);
                i = close;
                continue;
            }
            if (t[i] == '{') {
                const size_t paren = FindTop(stmt, "(");
                const size_t eq = FindTop(stmt, "=");
                if (paren != std::string::npos && (eq == std::string::npos || paren < eq)) {
                    function = true;
                    break;
                }
                const size_t close = MatchingClose(t, i);
                if (close == std::string::npos) {
                    break;
                }
                stmt += "{}";
                i = close;
                continue;
            }
            stmt += t[i];
        }
        if (function) {
            continue;
        }
        const size_t before = probe.members.size();
        probe.Declaration("<file>", stmt, p);
        for (size_t k = before; k < probe.members.size(); k++) {
            out.push_back(SrcMember{ file, probe.members[k].member, probe.members[k].where, true });
        }
    }
    probe.text = nullptr;
    return out;
}

// The body of a function DEFINITION named `site` ("OTrophy::HashState", "HashActors") in a stripped text, or npos.
std::pair<size_t, size_t> FindDefinition(const std::string& t, const std::string& site) {
    for (size_t p = t.find(site); p != std::string::npos; p = t.find(site, p + 1)) {
        if ((p > 0 && (IsIdentChar(t[p - 1]) || t[p - 1] == ':')) || !(p + site.size() < t.size())) {
            continue;
        }
        size_t q = p + site.size();
        while (q < t.size() && std::isspace((unsigned char) t[q])) {
            q++;
        }
        if (q >= t.size() || t[q] != '(') {
            continue;
        }
        q = MatchingClose(t, q);
        if (q == std::string::npos) {
            continue;
        }
        q++;
        while (q < t.size() && (std::isspace((unsigned char) t[q]) || IsIdentChar(t[q]))) {
            q++; // const, override
        }
        if (q < t.size() && t[q] == '{') {
            const size_t close = MatchingClose(t, q);
            if (close != std::string::npos) {
                return { q, close };
            }
        }
    }
    return { std::string::npos, std::string::npos };
}

CoverageScan ScanCoverageText(const std::string& raw, const std::string& file) {
    CoverageScan s;
    const std::string stripped = StripSource(raw);
    s.file = file;
    s.text = &stripped;
    s.Scope(0, stripped.size(), "");
    s.text = nullptr;
    return s;
}

const char* kParserFixture = R"FIX(
#include "x.h"
#define M(a) struct NotAClass { int x; };
// class Commented { int no; };
/* struct Blocked { int no; }; */
class ABase : public AActor {
  public:
    s16 a, b;                       // two declarators
    Vtx myVtx[12] = { { 1, 2 }, { 3, 4 } };
    FVector Pos{0.0f, 0.0f, 0.0f};
    static size_t _count;
    static constexpr int kLimit = 3;
    static const char* kName;
    const char* Name = "a;b{c}";
    std::map<uint32_t, std::vector<uint32_t>> Counts;
    std::function<void(int, float)> cb;
    u32 flags : 3;
    enum class Mode { A, B };
    Mode mode = Mode::A;
    struct Entry {
        OMole* Mole;
        bool Active;
    };
    std::vector<Entry> _entries;
    union {
        uint64_t crc;
        void* model;
    };
    ABase(const SpawnParams& p) : a(1), b(2) { for (int i = 0; i < 3; i++) { } }
    virtual void Tick() override;
    void Draw() const { if (a) { return; } };
    bool operator==(const ABase& o) const;
    ~ABase() = default;
  private:
    Player* _player = nullptr;
    enum MusicSeq Sequence;
};
EXTERN_C_START
EXTERN_C_END
namespace fwd { class Hasher; }
class Macroed {
    int m;
};
typedef struct {
    s16 isActive;
    Vec3f position;
} CarStuff;
namespace N { struct Inner : public OObject { int z; }; }
)FIX";

} // namespace

// The parser's own positive control: every construct the engine headers use, on a fixture, member by member.
static void test_coverage_parser() {
    const CoverageScan s = ScanCoverageText(kParserFixture, "fixture.h");
    std::vector<std::string> got;
    for (const SrcMember& m : s.members) {
        got.push_back(m.cls + "::" + m.member + (m.isStatic ? "(static)" : ""));
    }
    const std::vector<std::string> want = {
        "ABase::a",           "ABase::b",           "ABase::myVtx",         "ABase::Pos",
        "ABase::_count(static)", "ABase::kName(static)", "ABase::Name",     "ABase::Counts",
        "ABase::cb",          "ABase::flags",       "ABase::mode",          "ABase::Entry::Mole",
        "ABase::Entry::Active", "ABase::_entries",  "ABase::crc",           "ABase::model",
        "ABase::_player",     "ABase::Sequence",    "Macroed::m",           "CarStuff::isActive",
        "CarStuff::position", "Inner::z" };
    if (got != want) {
        std::fprintf(stderr, "  parser fixture members:");
        for (const std::string& g : got) {
            std::fprintf(stderr, " %s", g.c_str());
        }
        std::fprintf(stderr, "\n");
    }
    CHECK(got == want);
    std::vector<std::string> classes;
    for (const SrcClass& c : s.classes) {
        classes.push_back(c.name + (c.bases.empty() ? "" : ":" + c.bases[0]));
    }
    const std::vector<std::string> wantClasses = { "ABase:AActor", "ABase::Entry", "Macroed", "CarStuff",
                                                   "Inner:OObject" };
    CHECK(classes == wantClasses);
    CHECK(s.members.size() == want.size() && s.members[0].where == "fixture.h:8");

    // The .cpp statics sweep on its own fixture: file-scope, multi-line, brace-initialized and function-local statics
    // are found; static functions, const / constexpr statics, static_cast / static_assert and comments are not.
    const char* cpp = R"FIX(
static float sAngle = 0.0f;
static Vtx sVtx[2] = {
    { 1, 2 }, { 3, 4 },
};
static std::map<int,
                int> sMulti;
static const int kConst = 1;
static constexpr float kPi = 3.14f;
static const char* sTable[] = { "a", "b" };
static char* const kFixedPtr = nullptr;
static void Helper(int a) {
    static int sLocal = 3;
    int x = static_cast<int>(a);
}
static_assert(sizeof(int) == 4, "int");
// static int sCommented;
int NotStatic = 0;
)FIX";
    std::vector<std::string> statics;
    for (const SrcMember& m : ScanCppStatics(cpp, "fixture.cpp")) {
        statics.push_back(m.member + "@" + m.where);
    }
    const std::vector<std::string> wantStatics = { "sAngle@fixture.cpp:2", "sVtx@fixture.cpp:3", "sMulti@fixture.cpp:6",
                                                   "sTable@fixture.cpp:10", "sLocal@fixture.cpp:13" };
    if (statics != wantStatics) {
        std::fprintf(stderr, "  cpp statics fixture:");
        for (const std::string& x : statics) {
            std::fprintf(stderr, " %s", x.c_str());
        }
        std::fprintf(stderr, "\n");
    }
    CHECK(statics == wantStatics);
}

namespace {

struct CoverageSource {
    std::vector<SrcClass> classes;            // defined in kCoverageHeaders
    std::vector<SrcMember> members;           // of those classes
    std::vector<SrcClass> engineClasses;      // every class defined in any src/engine header (for root discovery)
    std::vector<SrcMember> otherStatics;      // class statics of classes NOT in kCoverageHeaders (engine, port/oracle)
    std::vector<SrcMember> cppStatics;        // file-scope / function-local statics of src/engine + port/oracle .cpp
    std::vector<std::pair<std::string, std::string>> code; // (raw, stripped) of each .cpp there: where hashing lives
    size_t files = 0;
};

CoverageSource ScanCoverageSource() {
    CoverageSource out;
    const std::filesystem::path root = std::filesystem::path(ORACLE_SOURCE_DIR) / "..";
    std::set<std::string> listed;
    for (const char* h : oracle::kCoverageHeaders) {
        listed.insert(h);
        const CoverageScan s = ScanCoverageText(ReadFile(root / h), h);
        out.files++;
        out.classes.insert(out.classes.end(), s.classes.begin(), s.classes.end());
        out.members.insert(out.members.end(), s.members.begin(), s.members.end());
    }
    for (const char* dir : { "src/engine", "src/port/oracle" }) {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(root / dir, ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            const std::string ext = it->path().extension().string();
            if (!it->is_regular_file() || (ext != ".h" && ext != ".cpp")) {
                continue;
            }
            const std::string rel = std::filesystem::relative(it->path(), root).generic_string();
            const std::string raw = ReadFile(it->path());
            if (ext == ".h") {
                const CoverageScan s = ScanCoverageText(raw, rel);
                out.engineClasses.insert(out.engineClasses.end(), s.classes.begin(), s.classes.end());
                if (listed.count(rel) == 0) {
                    for (const SrcMember& m : s.members) {
                        if (m.isStatic) { // keyed like a .cpp static: (file, "Class::name")
                            out.otherStatics.push_back(SrcMember{ rel, m.cls + "::" + m.member, m.where, true });
                        }
                    }
                }
            } else {
                const std::vector<SrcMember> st = ScanCppStatics(raw, rel);
                out.cppStatics.insert(out.cppStatics.end(), st.begin(), st.end());
                out.code.emplace_back(raw, StripSource(raw));
            }
        }
    }
    return out;
}

} // namespace

// "0 unclassified" as a test: a member added later fails here until it is hashed or excluded with a reason.
static void test_subclass_coverage() {
    const CoverageSource src = ScanCoverageSource();
    std::set<std::string> outOfScope;
    for (const oracle::OutOfScopeClass& o : oracle::kOutOfScopeClasses) {
        outOfScope.insert(o.cls);
        CHECK(o.reason != nullptr && std::strlen(o.reason) > 0);
    }
    // Every class deriving (transitively) from a root is defined in a covered header — a new actor in a new file fails.
    std::set<std::string> inScopeNames;
    for (const SrcClass& c : src.classes) {
        if (outOfScope.count(c.name) == 0) {
            inScopeNames.insert(c.name);
        }
    }
    std::set<std::string> derived(std::begin(oracle::kCoverageRoots), std::end(oracle::kCoverageRoots));
    for (bool grew = true; grew;) {
        grew = false;
        for (const SrcClass& c : src.engineClasses) {
            if (derived.count(c.name) == 0 && !c.bases.empty() && derived.count(c.bases[0]) != 0) {
                derived.insert(c.name);
                grew = true;
            }
        }
    }
    size_t subclasses = 0;
    for (const std::string& d : derived) {
        const auto* rootsEnd = std::end(oracle::kCoverageRoots);
        if (std::find(std::begin(oracle::kCoverageRoots), rootsEnd, d) != rootsEnd) {
            continue;
        }
        subclasses++;
        if (inScopeNames.count(d) == 0) {
            std::fprintf(stderr, "  subclass %s is not defined in a kCoverageHeaders file\n", d.c_str());
        }
        CHECK(inScopeNames.count(d) == 1);
    }
    // The classification: each member in exactly one table, each row naming a member that exists.
    std::set<std::pair<std::string, std::string>> members;
    size_t unclassified = 0;
    for (const SrcMember& m : src.members) {
        if (outOfScope.count(m.cls) != 0) {
            continue;
        }
        members.insert({ m.cls, m.member });
        int hashed = 0, excluded = 0;
        for (const oracle::CoverageRow& r : oracle::kHashed) {
            hashed += m.cls == r.cls && m.member == r.member;
        }
        for (const oracle::CoverageRow& r : oracle::kExcluded) {
            excluded += m.cls == r.cls && m.member == r.member;
        }
        if (hashed + excluded == 0 && ++unclassified <= 10) {
            std::fprintf(stderr, "  unclassified %s::%s%s (%s)\n", m.cls.c_str(), m.member.c_str(),
                         m.isStatic ? " [static]" : "", m.where.c_str());
        }
        if (hashed + excluded > 1) {
            std::fprintf(stderr, "  duplicated %s::%s (%d hashed, %d excluded)\n", m.cls.c_str(), m.member.c_str(),
                         hashed, excluded);
        }
        CHECK(hashed + excluded == 1);
    }
    if (unclassified > 10) {
        std::fprintf(stderr, "  … %zu unclassified in all\n", unclassified);
    }
    auto checkRows = [&](const oracle::CoverageRow* rows, size_t n) {
        for (size_t i = 0; i < n; i++) {
            const bool exists = members.count({ rows[i].cls, rows[i].member }) == 1;
            if (!exists) {
                std::fprintf(stderr, "  stale row %s::%s (no such member)\n", rows[i].cls, rows[i].member);
            }
            CHECK(exists);
            CHECK(rows[i].rule != nullptr && std::strlen(rows[i].rule) > 0);
        }
    };
    checkRows(oracle::kHashed, std::size(oracle::kHashed));
    for (const oracle::CoverageRow& r : oracle::kHashed) { // every rule is a documented one
        bool known = std::strncmp(r.rule, "group:", 6) == 0;
        for (const char* k : oracle::kRules) {
            known = known || std::strcmp(r.rule, k) == 0;
        }
        if (!known) {
            std::fprintf(stderr, "  %s::%s: rule \"%s\" is not in kRules\n", r.cls, r.member, r.rule);
        }
        CHECK(known);
    }
    checkRows(oracle::kExcluded, std::size(oracle::kExcluded));
    for (const std::string& c : outOfScope) {
        bool defined = false;
        for (const SrcClass& k : src.classes) {
            defined = defined || k.name == c;
        }
        if (!defined) {
            std::fprintf(stderr, "  stale out-of-scope class %s\n", c.c_str());
        }
        CHECK(defined);
    }
    // The code hashes what the table says: every kHashed row's name appears as a literal in its class's hash function
    // (a put() dropped from an override fails here, not only in a run). Rows hashed by another group's walk are
    // skipped.
    auto site = [](const std::string& cls, const char* rule) -> std::string {
        for (const oracle::HashSite& s : oracle::kHashSites) {
            if (cls == s.cls) {
                return s.site;
            }
        }
        return cls + (std::strcmp(rule, "statics") == 0 ? "::HashStatics" : "::HashState");
    };
    size_t sitesChecked = 0;
    for (const oracle::CoverageRow& r : oracle::kHashed) {
        if (std::strncmp(r.rule, "group:", 6) == 0) {
            continue;
        }
        const std::string fn = site(r.cls, r.rule);
        bool defined = false, named = false;
        for (const auto& [raw, stripped] : src.code) {
            const auto [b, e] = FindDefinition(stripped, fn);
            if (b == std::string::npos) {
                continue;
            }
            defined = true;
            named = named || raw.substr(b, e - b).find("\"" + std::string(r.member) + "\"") != std::string::npos;
        }
        if (!defined || !named) {
            std::fprintf(stderr, "  %s::%s: %s\n", r.cls, r.member,
                         !defined ? ("no definition of " + fn).c_str() : ("not put() by " + fn).c_str());
        }
        CHECK(defined && named);
        sitesChecked++;
    }
    CHECK(sitesChecked > 400);

    // Statics outside the class tables (FASE 1.4b.1 b): .cpp file-scope / function-local statics, and the class statics
    // of classes outside kCoverageHeaders. Each is hashed (named in its site's body) or excluded with a reason.
    std::vector<SrcMember> statics = src.cppStatics;
    statics.insert(statics.end(), src.otherStatics.begin(), src.otherStatics.end());
    std::set<std::pair<std::string, std::string>> staticKeys;
    for (const SrcMember& m : statics) {
        staticKeys.insert({ m.cls, m.member });
        int found = 0;
        for (const oracle::StaticRow& r : oracle::kStaticsHashed) {
            found += m.cls == r.file && m.member == r.name;
        }
        for (const oracle::StaticRow& r : oracle::kStaticsExcluded) {
            found += m.cls == r.file && m.member == r.name;
        }
        if (found != 1) {
            std::fprintf(stderr, "  static %s %s (%s): %s\n", m.cls.c_str(), m.member.c_str(), m.where.c_str(),
                         found == 0 ? "unclassified" : "in more than one row");
        }
        CHECK(found == 1);
    }
    for (const oracle::StaticRow& r : oracle::kStaticsHashed) {
        CHECK(staticKeys.count({ r.file, r.name }) == 1);
        bool named = false;
        for (const auto& [raw, stripped] : src.code) {
            const auto [b, e] = FindDefinition(stripped, r.rule);
            named = named || (b != std::string::npos && stripped.substr(b, e - b).find(r.name) != std::string::npos);
        }
        if (!named) {
            std::fprintf(stderr, "  static %s %s: not hashed by %s\n", r.file, r.name, r.rule);
        }
        CHECK(named);
    }
    for (const oracle::StaticRow& r : oracle::kStaticsExcluded) {
        if (staticKeys.count({ r.file, r.name }) != 1) {
            std::fprintf(stderr, "  stale static row %s %s\n", r.file, r.name);
        }
        CHECK(staticKeys.count({ r.file, r.name }) == 1);
        CHECK(std::strlen(r.rule) > 0);
    }
    // Positive control of the static sweep: the two hoisted angles, Thwomp's hoisted temp_s7 and a brace-initialized
    // one.
    CHECK(staticKeys.count({ "src/engine/actors/SpaghettiShip.cpp", "sSpaghettiShipAngle" }) == 1);
    CHECK(staticKeys.count({ "src/engine/actors/Starship.cpp", "sStarshipAngle" }) == 1);
    CHECK(staticKeys.count({ "src/engine/objects/Thwomp.cpp", "sThwompTempS7" }) == 1);
    CHECK(statics.size() > 10);

    // Positive control: the scan can see (measured at 1.4b: the clang record layouts list 38 AActor/OObject
    // subclasses).
    CHECK(src.files >= 60);
    CHECK(members.size() > 300);
    CHECK(subclasses >= 38);
    CHECK(members.count({ "ATrain", "Locomotive" }) == 1);
    CHECK(members.count({ "OBombKart", "_target" }) == 1);
    CHECK(members.count({ "PlayerBombKart", "surfaceHeight" }) == 1);
}

static int print_coverage() {
    const CoverageSource src = ScanCoverageSource();
    for (const SrcMember& m : src.members) {
        std::printf("%s · %s%s · %s\n", m.cls.c_str(), m.member.c_str(), m.isStatic ? " [static]" : "",
                    m.where.c_str());
    }
    for (const SrcClass& c : src.engineClasses) {
        std::printf("#class %s : %s · %s\n", c.name.c_str(), c.bases.empty() ? "" : c.bases[0].c_str(),
                    c.where.c_str());
    }
    for (const SrcMember& m : src.cppStatics) {
        std::printf("#static %s · %s · %s\n", m.cls.c_str(), m.member.c_str(), m.where.c_str());
    }
    for (const SrcMember& m : src.otherStatics) {
        std::printf("#static %s · %s · %s\n", m.cls.c_str(), m.member.c_str(), m.where.c_str());
    }
    std::printf("#files %zu members %zu\n", src.files, src.members.size());
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.4c — the C-globals critic and the dispatch critic. Every file-scope and function-local non-const definition of
// every C file the game compiles is re-derived FROM SOURCE TEXT (the file list comes from CMakeLists.txt's own globs);
// the compiler's IR (1.4c/globals.py: which of them an iteration stores to) is the second method.

namespace {

struct CDef {
    std::string file;   // repo-relative
    std::string symbol; // the IR's name: "<function>.<name>" for a function-local static
    std::string where;  // file:line
};

struct CMacroUse { // a file-scope statement that is one ALL-CAPS macro invocation: what it defines, the IR alone can see
    std::string name;
    std::string where; // file:line
};

bool HasWord(const std::string& s, const char* w) {
    for (const std::string& x : Idents(s)) {
        if (x == w) {
            return true;
        }
    }
    return false;
}

// The name one declarator declares (initializer and top-level array bounds already cut): inside "(*name)" for a pointer
// to a function or to an array, else the last identifier ("* const p" -> p).
std::string DeclaratorName(const std::string& d) {
    std::string inner = d;
    const size_t open = FindTop(d, "(");
    if (open != std::string::npos) {
        const size_t close = MatchingClose(d, open);
        inner = d.substr(open + 1, close == std::string::npos ? std::string::npos : close - open - 1);
        inner = inner.substr(0, FindTop(inner, "[("));
    }
    std::vector<std::string> ids = Idents(inner);
    while (!ids.empty() && (ids.back() == "const" || ids.back() == "volatile" || ids.back() == "restrict")) {
        ids.pop_back();
    }
    return ids.empty() ? "" : ids.back();
}

// Leading qualifier macros (UNUSED, ALIGNED8, …) of a C declaration: an ALL-CAPS word not followed by '(' is dropped only
// while at least two identifiers (a type and a name) still follow it. The decomp's type and variable names are often
// ALL-CAPS too (RGBA16, D_800E74A8), which 1.4b's C++ DropMacros would eat.
std::string DropCMacros(std::string s) {
    for (;;) {
        s = Trim(s);
        const std::vector<std::string> w = Idents(s);
        if (w.size() < 3 || s.find(w[0]) != 0 ||
            std::any_of(w[0].begin(), w[0].end(), [](char ch) { return std::islower((unsigned char) ch); })) {
            return s;
        }
        const std::string rest = Trim(s.substr(w[0].size()));
        const std::string head = rest.substr(0, FindTop(rest, "[=("));
        if ((!rest.empty() && rest[0] == '(') || Idents(head).size() < 2) {
            return s;
        }
        s = rest;
    }
}

// The C preprocessor's conditionals, as the macOS arm64 Release build evaluates them: lines in an inactive branch become
// blank (newlines kept). Macros come from cmake/SetFlags.cmake's target_compile_definitions, the compiler, and the
// file's own #define / #undef; an expression naming anything else is UNKNOWN and keeps every branch.
std::string ActiveCText(const std::string& raw) {
    std::map<std::string, long> defined = { { "NDEBUG", 1 },       { "VERSION_US", 1 }, { "ENABLE_RUMBLE", 1 },
                                            { "F3DEX_GBI", 1 },    { "_LANGUAGE_C", 1 }, { "_USE_MATH_DEFINES", 1 },
                                            { "NON_MATCHING", 1 }, { "NON_EQUIVALENT", 1 }, { "AVOID_UB", 1 },
                                            { "__clang__", 1 },    { "__GNUC__", 4 },   { "__aarch64__", 1 },
                                            { "DVDL", 0 } }; // DVDL: include/debug.h:17
    std::set<std::string> undefined = { "TARGET_N64", "VERSION_EU", "VERSION_EU_1_0", "DEBUG", "MIPS_TO_C",
                                        "AVOID_UB_WIP", "__SANITIZE_ADDRESS__", "__SSE2__", "CRASH_SCREEN_ENHANCEMENT",
                                        "__cplusplus" };
    enum class V { False, True, Unknown };
    // Recursive descent over || && ! ( ) defined(X) / defined X, integers and identifiers; nullopt = unknown.
    auto eval = [&](std::string e) -> V {
        e = e.substr(0, e.find("//"));
        size_t i = 0;
        auto skip = [&] {
            while (i < e.size() && std::isspace((unsigned char) e[i])) {
                i++;
            }
        };
        auto ident = [&] {
            skip();
            const size_t b = i;
            while (i < e.size() && IsIdentChar(e[i])) {
                i++;
            }
            return e.substr(b, i - b);
        };
        std::function<int(void)> orExpr; // -1 unknown, else 0/1
        std::function<int(void)> unary = [&]() -> int {
            skip();
            if (i < e.size() && e[i] == '!') {
                i++;
                const int v = unary();
                return v < 0 ? -1 : !v;
            }
            if (i < e.size() && e[i] == '(') {
                i++;
                const int v = orExpr();
                skip();
                if (i < e.size() && e[i] == ')') {
                    i++;
                }
                return v;
            }
            const std::string w = ident();
            if (w == "defined") {
                skip();
                const bool paren = i < e.size() && e[i] == '(';
                if (paren) {
                    i++;
                }
                const std::string m = ident();
                skip();
                if (paren && i < e.size() && e[i] == ')') {
                    i++;
                }
                return defined.count(m) ? 1 : undefined.count(m) ? 0 : -1;
            }
            if (!w.empty() && std::isdigit((unsigned char) w[0])) {
                return std::strtol(w.c_str(), nullptr, 0) != 0;
            }
            if (defined.count(w)) {
                return defined[w] != 0;
            }
            return undefined.count(w) ? 0 : -1;
        };
        std::function<int(void)> andExpr = [&]() -> int {
            int v = unary();
            for (skip(); e.compare(i, 2, "&&") == 0; skip()) {
                i += 2;
                const int r = unary();
                v = (v == 0 || r == 0) ? 0 : (v < 0 || r < 0) ? -1 : 1;
            }
            return v;
        };
        orExpr = [&]() -> int {
            int v = andExpr();
            for (skip(); e.compare(i, 2, "||") == 0; skip()) {
                i += 2;
                const int r = andExpr();
                v = (v == 1 || r == 1) ? 1 : (v < 0 || r < 0) ? -1 : 0;
            }
            return v;
        };
        const int v = orExpr();
        skip();
        return (v < 0 || i < e.size()) ? V::Unknown : v ? V::True : V::False;
    };
    struct Frame {
        bool parent, taken, unknown;
    };
    std::vector<Frame> stack;
    bool active = true;
    std::string out;
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t eol = raw.find('\n', pos);
        if (eol == std::string::npos) {
            eol = raw.size();
        }
        const std::string line = raw.substr(pos, eol - pos);
        const std::string t = Trim(line);
        bool keep = active;
        if (!t.empty() && t[0] == '#') {
            const std::string d = Trim(t.substr(1));
            const std::vector<std::string> w = Idents(d);
            const std::string kw = w.empty() ? "" : w[0];
            const std::string arg = Trim(d.substr(std::min(d.size(), kw.size())));
            if (kw == "if" || kw == "ifdef" || kw == "ifndef") {
                const std::string m = Idents(arg).empty() ? "" : Idents(arg)[0];
                const V v = kw == "if" ? eval(arg)
                            : (defined.count(m) || undefined.count(m))
                                ? ((defined.count(m) != 0) == (kw == "ifdef") ? V::True : V::False)
                                : V::Unknown;
                stack.push_back(Frame{ active, v == V::True, v == V::Unknown });
                active = active && v != V::False;
            } else if (kw == "elif" && !stack.empty()) {
                Frame& f = stack.back();
                if (f.unknown) {
                    active = f.parent; // an earlier branch was unknown: keep this one too
                } else if (f.taken) {
                    active = false;
                } else {
                    const V v = eval(arg);
                    f.unknown = v == V::Unknown;
                    f.taken = v == V::True;
                    active = f.parent && v != V::False;
                }
            } else if (kw == "else" && !stack.empty()) {
                Frame& f = stack.back();
                active = f.unknown ? f.parent : f.parent && !f.taken;
                f.taken = true;
            } else if (kw == "endif" && !stack.empty()) {
                active = stack.back().parent;
                stack.pop_back();
            } else if (active && kw == "define" && w.size() >= 2) {
                defined[w[1]] = 1;
                undefined.erase(w[1]);
            } else if (active && kw == "undef" && w.size() >= 2) {
                defined.erase(w[1]);
                undefined.insert(w[1]);
            }
            // `keep` stays the state BEFORE the directive: an #include / #define in a dead branch is not text, or the include
            // crawler follows it (it did: World.h, a C++ header, reached through `#ifdef __cplusplus` lines).
        }
        out += keep ? line : std::string();
        if (eol < raw.size()) {
            out += '\n';
        }
        pos = eol + 1;
    }
    return out;
}

// An ALL-CAPS identifier (letters, digits, '_'; at least one letter, none lower-case): the decomp's macro spelling.
bool IsMacroName(const std::string& s) {
    bool letter = false;
    for (size_t k = 0; k < s.size(); k++) {
        if (!IsIdentChar(s[k]) || std::islower((unsigned char) s[k]) || (k == 0 && std::isdigit((unsigned char) s[k]))) {
            return false;
        }
        letter = letter || std::isupper((unsigned char) s[k]);
    }
    return letter;
}

// Whether the OBJECT a declarator names is const: `const` binds the object only when no '*' follows the last one, so
// `const char* p` is mutable state and `char* const p` / `const u8 tbl[]` are not.
bool ConstObject(const std::string& spec, const std::string& decl) {
    const size_t star = decl.rfind('*');
    if (star != std::string::npos) {
        return HasWord(decl.substr(star + 1), "const");
    }
    return HasWord(spec, "const") || HasWord(decl, "const");
}

// One declaration statement (brace bodies already collapsed to "{}"). `fn` is the enclosing function, "" at file scope.
void CStatement(const std::string& raw, const std::string& file, const std::string& where, const std::string& fn,
                std::vector<CDef>& out) {
    const std::string stmt = DropCMacros(Trim(raw));
    if (stmt.empty() || StartsWithWord(stmt, "typedef") || StartsWithWord(stmt, "extern")) {
        return;
    }
    const std::vector<std::string> pieces = SplitTop(stmt, ',');
    auto cut = [](std::string d) {
        d = d.substr(0, FindTop(d, "="));
        const size_t b = FindTop(d, "[");
        return Trim(b == std::string::npos ? d : d.substr(0, b));
    };
    const std::string first = cut(pieces[0]);
    if (first.size() >= 2 && first.compare(first.size() - 2, 2, "{}") == 0) {
        return; // a tag definition with no declarator: `struct S {…};`, `enum {…};`
    }
    const size_t paren = FindTop(first, "(");
    if (paren != std::string::npos) {
        size_t q = paren + 1;
        while (q < first.size() && std::isspace((unsigned char) first[q])) {
            q++;
        }
        if (q >= first.size() || first[q] != '*') {
            return; // a prototype: a top-level '(' that does not open a "(*name)" declarator
        }
    }
    const std::string name0 = DeclaratorName(first);
    if (name0.empty()) {
        return;
    }
    if ((StartsWithWord(first, "struct") || StartsWithWord(first, "union") || StartsWithWord(first, "enum")) &&
        Idents(first).size() == 2 && pieces.size() == 1 && first.find("{}") == std::string::npos) {
        return; // a forward declaration `struct S;`
    }
    // The specifiers end where the first declarator begins: its first top-level '*', its "(*", or its name.
    size_t namePos = std::string::npos;
    for (size_t k = first.rfind(name0); k != std::string::npos; k = k == 0 ? std::string::npos : first.rfind(name0, k - 1)) {
        if ((k == 0 || !IsIdentChar(first[k - 1])) &&
            (k + name0.size() >= first.size() || !IsIdentChar(first[k + name0.size()]))) {
            namePos = k;
            break;
        }
    }
    const size_t specEnd = std::min({ FindTop(first, "*"), paren, namePos });
    const std::string spec = first.substr(0, specEnd);
    for (size_t k = 0; k < pieces.size(); k++) {
        const std::string decl = k == 0 ? first.substr(specEnd) : cut(pieces[k]);
        const std::string name = DeclaratorName(decl);
        if (name.empty() || ConstObject(spec, decl)) {
            continue;
        }
        out.push_back(CDef{ file, fn.empty() ? name : fn + "." + name, where });
    }
}

struct CScanner {
    std::string file;
    std::string t; // stripped
    std::vector<size_t> lineStarts;
    std::vector<CDef> out;
    std::vector<CMacroUse> macros;

    CScanner(const std::string& raw, const std::string& f) : file(f), t(StripSource(ActiveCText(raw))) {
        // GLOBAL_ASM("…") (the NON_MATCHING #else branches; the preprocessor lines around it are already blanked) is
        // not followed by ';': blank it so it cannot merge with the next statement.
        for (size_t p = t.find("GLOBAL_ASM"); p != std::string::npos; p = t.find("GLOBAL_ASM", p + 1)) {
            const size_t open = t.find('(', p);
            const size_t close = open == std::string::npos ? std::string::npos : MatchingClose(t, open);
            if (close != std::string::npos) {
                for (size_t k = p; k <= close; k++) {
                    t[k] = t[k] == '\n' ? '\n' : ' ';
                }
            }
        }
        lineStarts.push_back(0);
        for (size_t i = 0; i < t.size(); i++) {
            if (t[i] == '\n') {
                lineStarts.push_back(i + 1);
            }
        }
    }

    std::string Where(size_t pos) const {
        const size_t line = (size_t) (std::upper_bound(lineStarts.begin(), lineStarts.end(), pos) - lineStarts.begin());
        return file + ":" + std::to_string(line);
    }

    // `static` declarations inside a function body [b, e) — the IR names them "<function>.<name>".
    void FunctionStatics(size_t b, size_t e, const std::string& fn) {
        for (size_t p = t.find("static", b); p != std::string::npos && p < e; p = t.find("static", p + 6)) {
            if ((p > 0 && IsIdentChar(t[p - 1])) || (p + 6 < t.size() && IsIdentChar(t[p + 6]))) {
                continue;
            }
            std::string stmt;
            size_t i = p;
            for (; i < e && t[i] != ';'; i++) {
                if (t[i] == '(' || t[i] == '[' || t[i] == '{') {
                    const size_t close = MatchingClose(t, i);
                    if (close == std::string::npos || close > e) {
                        break;
                    }
                    stmt += t[i] == '{' ? std::string("{}") : t.substr(i, close - i + 1);
                    i = close;
                    continue;
                }
                stmt += t[i];
            }
            CStatement(stmt, file, Where(p), fn, out);
            p = i;
        }
    }

    void FileScope() {
        std::string stmt;
        size_t stmtPos = 0;
        for (size_t i = 0; i < t.size(); i++) {
            const char c = t[i];
            if (stmt.empty()) {
                if (std::isspace((unsigned char) c)) {
                    continue;
                }
                stmtPos = i;
            }
            if (c == '(' || c == '[') {
                const size_t close = MatchingClose(t, i);
                if (close == std::string::npos) {
                    return;
                }
                if (c == '(' && IsMacroName(Trim(stmt))) {
                    // `NAME(args)` alone: a statement when ';' follows, or when the next token starts a later line and
                    // continues no declaration. Without this split it swallows the definition after it as a "prototype".
                    const size_t j = t.find_first_not_of(" \t\r\n", close + 1);
                    const bool semi = j != std::string::npos && t[j] == ';';
                    const bool ends = j == std::string::npos || (t.find('\n', close + 1) < j && std::strchr("{=,;(", t[j]) == nullptr);
                    if (semi || ends) {
                        macros.push_back(CMacroUse{ Trim(stmt), Where(stmtPos) });
                        stmt.clear();
                        i = semi ? j : close;
                        continue;
                    }
                }
                stmt += t.substr(i, close - i + 1);
                i = close;
                continue;
            }
            if (c == '{') {
                const size_t close = MatchingClose(t, i);
                if (close == std::string::npos) {
                    return;
                }
                const std::string head = DropCMacros(Trim(stmt));
                const size_t p = FindTop(head, "(");
                if ((head.empty() || head.back() != '=') && p != std::string::npos) {
                    const std::vector<std::string> ids = Idents(head.substr(0, p));
                    FunctionStatics(i + 1, close, ids.empty() ? "" : ids.back()); // a function body
                    stmt.clear();
                    i = close;
                    continue;
                }
                stmt += "{}"; // an initializer, or a struct / union / enum body
                i = close;
                continue;
            }
            if (c == ';') {
                CStatement(stmt, file, Where(stmtPos), "", out);
                stmt.clear();
                continue;
            }
            stmt += c;
        }
    }
};

struct CFileScan {
    std::vector<CDef> defs;
    std::vector<CMacroUse> macros;
};

CFileScan ScanCFile(const std::string& raw, const std::string& file) {
    CScanner s(raw, file);
    s.FileScope();
    return CFileScan{ s.out, s.macros };
}

std::vector<CDef> ScanCDefinitions(const std::string& raw, const std::string& file) {
    return ScanCFile(raw, file).defs;
}

struct CFileList {
    std::vector<std::string> files;      // repo-relative, sorted
    std::vector<std::string> unresolved; // `#include "….inc.c"` lines that name no file on disk (generated)
    bool incFilter = false;              // CMakeLists.txt still drops *.inc.c from the build list
    size_t headers = 0;                  // of `files`, the game headers reached by #include
};

// The C files the game compiles: CMakeLists.txt's own GLOB / GLOB_RECURSE patterns that end in ".c", minus "*.inc.c"
// (its list(FILTER … EXCLUDE …)), plus every *.inc.c those files #include (their definitions live in the includer's TU).
CFileList CompiledCFiles() {
    namespace fs = std::filesystem;
    const fs::path root = fs::path(ORACLE_SOURCE_DIR) / "..";
    const std::string cm = ReadFile(root / "CMakeLists.txt");
    CFileList out;
    out.incFilter = cm.find("list(FILTER ALL_FILES EXCLUDE REGEX \".*.inc.c\")") != std::string::npos;
    auto isInc = [](const std::string& f) { return f.size() > 6 && f.compare(f.size() - 6, 6, ".inc.c") == 0; };
    std::set<std::string> files;
    for (size_t p = cm.find("file("); p != std::string::npos; p = cm.find("file(", p + 5)) {
        if (p > 0 && IsIdentChar(cm[p - 1])) {
            continue;
        }
        const size_t close = MatchingClose(cm, p + 4);
        if (close == std::string::npos) {
            break;
        }
        const std::string block = cm.substr(p, close - p);
        const bool recurse = block.find("GLOB_RECURSE") != std::string::npos;
        if (!recurse && block.find("GLOB") == std::string::npos) {
            continue;
        }
        for (size_t q = block.find('"'); q != std::string::npos;) {
            const size_t q2 = block.find('"', q + 1);
            if (q2 == std::string::npos) {
                break;
            }
            const std::string pat = block.substr(q + 1, q2 - q - 1);
            q = block.find('"', q2 + 1);
            if (pat.size() < 2 || pat.compare(pat.size() - 2, 2, ".c") != 0) {
                continue;
            }
            const size_t star = pat.find('*');
            if (star == std::string::npos) {
                if (fs::is_regular_file(root / pat)) {
                    files.insert(pat);
                }
                continue;
            }
            const std::string dir = pat.substr(0, pat.rfind('/', star));
            const std::string suffix = pat.substr(star + 1);
            auto take = [&](const fs::directory_entry& e) {
                const std::string name = e.path().filename().string();
                if (e.is_regular_file() && name.size() >= suffix.size() &&
                    name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
                    files.insert(fs::relative(e.path(), root).generic_string());
                }
            };
            std::error_code ec;
            if (recurse) {
                for (auto it = fs::recursive_directory_iterator(root / dir, ec);
                     !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    take(*it);
                }
            } else {
                for (auto it = fs::directory_iterator(root / dir, ec); !ec && it != fs::directory_iterator();
                     it.increment(ec)) {
                    take(*it);
                }
            }
        }
    }
    for (auto it = files.begin(); it != files.end();) {
        it = isInc(*it) ? files.erase(it) : std::next(it);
    }
    // Then everything those files #include (active lines only) that resolves inside the game's own include directories
    // (the compile line's -I: the repo root, include, include/assets, src): the *.inc.c files, and the headers — a
    // header that DEFINES a variable defines it in every TU that includes it. libultraship / torch / build-cmake are
    // not the game's.
    const fs::path canonRoot = fs::weakly_canonical(root);
    std::vector<std::string> todo(files.begin(), files.end());
    while (!todo.empty()) {
        const std::string f = todo.back();
        todo.pop_back();
        const std::string raw = ActiveCText(ReadFile(root / f));
        for (size_t p = raw.find("#include"); p != std::string::npos; p = raw.find("#include", p + 8)) {
            const size_t bol = raw.rfind('\n', p);
            const size_t b0 = bol == std::string::npos ? 0 : bol + 1;
            if (!Trim(raw.substr(b0, p - b0)).empty()) {
                continue; // not at the start of a line (a commented-out include)
            }
            const size_t eol = std::min(raw.find('\n', p), raw.size());
            const std::string line = raw.substr(p + 8, eol - p - 8);
            const size_t q1 = line.find_first_of("\"<");
            const size_t q2 = q1 == std::string::npos ? q1 : line.find_first_of("\">", q1 + 1);
            if (q2 == std::string::npos) {
                continue;
            }
            const std::string inc = line.substr(q1 + 1, q2 - q1 - 1);
            std::vector<fs::path> cands;
            if (line[q1] == '"') {
                cands.push_back((root / f).parent_path() / inc);
            }
            for (const char* d : { ".", "include", "include/assets", "src" }) {
                cands.push_back(root / d / inc);
            }
            std::string found;
            for (const fs::path& cand : cands) {
                if (found.empty() && fs::is_regular_file(cand)) {
                    found = fs::relative(fs::weakly_canonical(cand), canonRoot).generic_string();
                }
            }
            if (found.empty()) {
                if (isInc(inc)) {
                    out.unresolved.push_back(f + ": " + inc);
                }
                continue;
            }
            if (found.rfind("libultraship/", 0) == 0 || found.rfind("torch/", 0) == 0 ||
                found.rfind("build-cmake", 0) == 0 || found.rfind("..", 0) == 0) {
                continue;
            }
            if (files.insert(found).second) {
                todo.push_back(found);
                out.headers += found.size() > 2 && found.compare(found.size() - 2, 2, ".h") == 0;
            }
        }
    }
    out.files.assign(files.begin(), files.end());
    return out;
}

struct CGlobalsSource {
    CFileList list;
    std::vector<CDef> defs;       // unique (symbol, file)
    std::vector<CMacroUse> macros; // every file-scope macro statement, in file order
};

CGlobalsSource ScanCGlobalsSource() {
    CGlobalsSource out;
    out.list = CompiledCFiles();
    const std::filesystem::path root = std::filesystem::path(ORACLE_SOURCE_DIR) / "..";
    std::set<std::pair<std::string, std::string>> seen;
    for (const std::string& f : out.list.files) {
        const CFileScan scan = ScanCFile(ReadFile(root / f), f);
        for (const CDef& d : scan.defs) {
            if (seen.insert({ d.symbol, d.file }).second) {
                out.defs.push_back(d);
            }
        }
        out.macros.insert(out.macros.end(), scan.macros.begin(), scan.macros.end());
    }
    return out;
}

const char* kCParserFixture = R"FIX(
#include "x.h"
s16 D_1, D_2;
s32 D_3 = -1;
const u8 kConstTable[] = { 1, 2 };
const char* sNames[] = { "a;b", "c" };
char* const kFixed = 0;
static s32 sFileStatic;
Vtx D_4[] = {
    { { 1, 2 } },
};
struct Foo gFoo;
struct { s32 a; } gAnon;
typedef struct { s32 b; } Bar;
struct Tag { s32 c; };
struct Fwd;
extern s32 gExtern;
void proto(s32 a);
u8 (*gCloudTexture)[1024];
void (*gCallbacks[2])(void) = { 0, 0 };
UNUSED s32 D_5;
u8 sPool[16] ALIGNED8;
enum Mode gMode;
s32 *gPtrA, gIntB;
s32 func(s32 x) {
    static s32 sLocal = 0;
    static const s32 kLocal = 1;
    s32 notStatic = 2;
    if (x) {
        static f32 sNested[3];
    }
    return x;
}
GLOBAL_ASM("asm/x.s")
s32 D_6;
// s32 gCommented;
/* s32 gBlocked; */
DECLARE_THING(gA)
DECLARE_THING(gB)
u8* gAfterMacros[] = { 0 };
#ifdef __cplusplus
#include "cpp_only.h"
s32 gCppOnly;
#endif
)FIX";

} // namespace

// The C scanner's own positive control: every construct the game's C files use, on a fixture, definition by definition.
static void test_cglobal_parser() {
    std::vector<std::string> got;
    for (const CDef& d : ScanCDefinitions(kCParserFixture, "fixture.c")) {
        got.push_back(d.symbol + "@" + d.where.substr(d.where.find(':') + 1));
    }
    const std::vector<std::string> want = { "D_1@3",           "D_2@3",           "D_3@4",          "sNames@6",
                                            "sFileStatic@8",   "D_4@9",           "gFoo@12",        "gAnon@13",
                                            "gCloudTexture@19", "gCallbacks@20",  "D_5@21",         "sPool@22",
                                            "gMode@23",        "gPtrA@24",        "gIntB@24",       "func.sLocal@26",
                                            "func.sNested@30", "D_6@35",          "gAfterMacros@40" };
    if (got != want) {
        std::fprintf(stderr, "  C parser fixture definitions:");
        for (const std::string& g : got) {
            std::fprintf(stderr, " %s", g.c_str());
        }
        std::fprintf(stderr, "\n");
    }
    CHECK(got == want);
    // A file-scope macro invocation with no ';' is its own statement (kart_dma.c's DECLARE_KART_*): it is recorded, and
    // it does not swallow the definition after it.
    std::vector<std::string> macros;
    for (const CMacroUse& m : ScanCFile(kCParserFixture, "fixture.c").macros) {
        macros.push_back(m.name + "@" + m.where.substr(m.where.find(':') + 1));
    }
    const std::vector<std::string> wantMacros = { "DECLARE_THING@38", "DECLARE_THING@39" };
    if (macros != wantMacros) {
        std::fprintf(stderr, "  C parser fixture macro invocations:");
        for (const std::string& m : macros) {
            std::fprintf(stderr, " %s", m.c_str());
        }
        std::fprintf(stderr, "\n");
    }
    CHECK(macros == wantMacros);
    // An #include in an inactive branch is not followed (the include crawler reads ActiveCText's output).
    CHECK(ActiveCText(kCParserFixture).find("cpp_only.h") == std::string::npos);
}

namespace {

// The rows of the three tables, keyed (symbol, file); the snapshot's symbols are space-separated.
std::map<std::pair<std::string, std::string>, std::vector<std::string>> CGlobalRows() {
    std::map<std::pair<std::string, std::string>, std::vector<std::string>> rows;
    for (const oracle::CGlobalRow& r : oracle::kCGlobalsHashed) {
        rows[{ r.symbol, r.file }].push_back("hashed");
    }
    for (const oracle::CGlobalRow& r : oracle::kCGlobalsExcluded) {
        rows[{ r.symbol, r.file }].push_back("excluded");
    }
    for (const oracle::CGlobalSnapshot& s : oracle::kCGlobalsNotStored) {
        for (const std::string& sym : SplitTop(s.symbols, ' ')) {
            if (!Trim(sym).empty()) {
                rows[{ Trim(sym), s.file }].push_back(std::string("not-stored:") + s.irClass);
            }
        }
    }
    return rows;
}

std::string GroupSite(const std::string& rule) { // "group:<g>" -> the function that hashes the group
    static const std::pair<const char*, const char*> kSites[] = {
        { "rng", "HashRng" },         { "race", "HashRace" },       { "players", "HashPlayers" },
        { "controllers", "HashControllers" }, { "objects", "HashObjects" }, { "cameras", "HashCameras" },
        { "racearrays", "HashRaceArrays" },   { "world", "World::HashState" } };
    for (const auto& [g, site] : kSites) {
        if (rule == std::string("group:") + g) {
            return site;
        }
    }
    return "";
}

} // namespace

// "0 unclassified" for the C globals: a definition added later fails here until it is hashed, excluded with a reason, or
// (if no iteration stores to it) listed in the snapshot with its IR class.
static void test_cglobal_coverage() {
    const CGlobalsSource src = ScanCGlobalsSource();
    const auto rows = CGlobalRows();
    CHECK(src.list.incFilter);
    size_t unclassified = 0, duplicated = 0;
    std::set<std::pair<std::string, std::string>> defs;
    for (const CDef& d : src.defs) {
        defs.insert({ d.symbol, d.file });
        const auto it = rows.find({ d.symbol, d.file });
        const size_t n = it == rows.end() ? 0 : it->second.size();
        if (n == 0 && ++unclassified <= 10) {
            std::fprintf(stderr, "  unclassified C global %s (%s)\n", d.symbol.c_str(), d.where.c_str());
        }
        if (n > 1 && ++duplicated <= 10) {
            std::fprintf(stderr, "  C global %s (%s) is in %zu table rows\n", d.symbol.c_str(), d.where.c_str(), n);
        }
        CHECK(n == 1);
    }
    if (unclassified > 10) {
        std::fprintf(stderr, "  … %zu unclassified C globals in all\n", unclassified);
    }
    size_t stale = 0;
    for (const auto& [key, tables] : rows) {
        if (defs.count(key) == 0 && ++stale <= 10) {
            std::fprintf(stderr, "  stale C global row %s (%s): no such definition\n", key.first.c_str(), key.second.c_str());
        }
        CHECK(defs.count(key) == 1);
    }
    for (const oracle::CGlobalRow& r : oracle::kCGlobalsExcluded) {
        CHECK(r.rule != nullptr && std::strlen(r.rule) > 0);
    }
    // Macro statements: each (file, macro) pair is one kCGlobalMacros row with its exact invocation count.
    std::map<std::pair<std::string, std::string>, int> macroUses;
    for (const CMacroUse& m : src.macros) {
        macroUses[{ m.where.substr(0, m.where.rfind(':')), m.name }]++;
    }
    for (const auto& [key, n] : macroUses) {
        int rowUses = -1;
        for (const oracle::CGlobalMacroRow& r : oracle::kCGlobalMacros) {
            rowUses = key == std::make_pair(std::string(r.file), std::string(r.macro)) ? r.uses : rowUses;
        }
        if (rowUses != n) {
            std::fprintf(stderr, "  macro statement %s in %s: %d invocations, kCGlobalMacros says %d\n", key.second.c_str(),
                         key.first.c_str(), n, rowUses);
        }
        CHECK(rowUses == n);
    }
    for (const oracle::CGlobalMacroRow& r : oracle::kCGlobalMacros) {
        const bool seen = macroUses.count({ r.file, r.macro }) == 1;
        if (!seen) {
            std::fprintf(stderr, "  stale kCGlobalMacros row %s (%s)\n", r.macro, r.file);
        }
        CHECK(seen && r.reason != nullptr && std::strlen(r.reason) > 0);
    }
    static const char* const kIrClasses[] = { "ESCAPES-only", "NEVER-WRITTEN", "WRITTEN-init-only", "IR-CONSTANT",
                                              "ABSENT" };
    for (const oracle::CGlobalSnapshot& s : oracle::kCGlobalsNotStored) {
        bool known = false;
        for (const char* k : kIrClasses) {
            known = known || std::strcmp(s.irClass, k) == 0;
        }
        CHECK(known);
    }
    // The code hashes what the table says: every kCGlobalsHashed row's name is an identifier in its site's body
    // (HashCGlobals, or the group's own walk for group:<g>).
    const CoverageSource code = ScanCoverageSource();
    std::map<std::string, std::set<std::string>> siteIdents;
    auto identsOf = [&](const std::string& site) -> const std::set<std::string>* {
        auto it = siteIdents.find(site);
        if (it != siteIdents.end()) {
            return &it->second;
        }
        bool defined = false;
        std::set<std::string> ids;
        for (const auto& [raw, stripped] : code.code) {
            const auto [b, e] = FindDefinition(stripped, site);
            if (b != std::string::npos) {
                defined = true;
                for (const std::string& w : Idents(stripped.substr(b, e - b))) {
                    ids.insert(w);
                }
            }
        }
        if (!defined) {
            return nullptr;
        }
        return &(siteIdents[site] = ids);
    };
    for (const oracle::CGlobalRow& r : oracle::kCGlobalsHashed) {
        std::string site = GroupSite(r.rule);
        if (site.empty()) {
            bool known = false;
            for (const char* k : oracle::kCGlobalRules) {
                known = known || std::strcmp(r.rule, k) == 0;
            }
            if (!known) {
                std::fprintf(stderr, "  C global %s: rule \"%s\" is not documented\n", r.symbol, r.rule);
            }
            CHECK(known);
            site = "HashCGlobals";
        }
        const std::set<std::string>* ids = identsOf(site);
        const bool named = ids != nullptr && ids->count(r.symbol) == 1;
        if (!named) {
            std::fprintf(stderr, "  C global %s (%s): %s\n", r.symbol, r.file,
                         ids == nullptr ? ("no definition of " + site).c_str() : ("not hashed by " + site).c_str());
        }
        CHECK(named);
    }
    // Positive control: the file list and the scanner can see. Measured at ff029646c: 115 .c + 39 .inc.c + 180 game
    // headers; 3610 definitions, of which the IR (1.4c/globals.py) lists 3589 and holds 8 as constants (13 dropped); the
    // IR's other 2480 C definitions are kart_dma.c's macro-generated tables (kCGlobalMacros), 40 macro statements.
    size_t incFiles = 0;
    for (const std::string& f : src.list.files) {
        incFiles += f.size() > 6 && f.compare(f.size() - 6, 6, ".inc.c") == 0;
    }
    CHECK(src.list.files.size() - incFiles - src.list.headers >= 110 && incFiles >= 35 && src.list.headers >= 150);
    CHECK(defs.size() >= 3500);
    CHECK(src.macros.size() == 40);
    for (const char* f : { "src/main.c", "src/racing/memory.c", "src/buffers/memory_pool.c", "courses/staff_ghost_data.c",
                           "src/os/guLookAtF.c", "src/racing/actors.c" }) {
        CHECK(std::find(src.list.files.begin(), src.list.files.end(), f) != src.list.files.end());
    }
    CHECK(std::find(src.list.files.begin(), src.list.files.end(), "src/os/osViTable.c") == src.list.files.end());
    CHECK(defs.count({ "D_801658CE", "src/code_80057C60.c" }) == 1);
    CHECK(defs.count({ "gRandomSeed16", "src/buffers/random.c" }) == 1);
    CHECK(defs.count({ "gCollisionGrid", "src/main.c" }) == 1);
    CHECK(defs.count({ "sMemoryPool", "src/racing/memory.c" }) == 1);
    CHECK(defs.count({ "sMemoryPool", "src/buffers/memory_pool.c" }) == 1);
}

// Every HashState / HashStatics owner is CALLED (the tower's W1-W6 survived the member critic: one deleted call line drops
// a whole class while the member rows still read "0 unclassified").
static void test_hash_dispatch() {
    const CoverageSource src = ScanCoverageSource();
    auto squash = [](const std::string& s) {
        std::string o;
        for (char c : s) {
            if (!std::isspace((unsigned char) c)) {
                o += c;
            }
        }
        return o;
    };
    auto body = [&](const std::string& site) -> std::string { // squashed body of the (single) definition, "" if none
        std::string out;
        int found = 0;
        for (const auto& [raw, stripped] : src.code) {
            const auto [b, e] = FindDefinition(stripped, site);
            if (b != std::string::npos) {
                out = squash(stripped.substr(b, e - b));
                found++;
            }
        }
        return found == 1 ? out : "";
    };
    auto count = [](const std::string& hay, const std::string& needle) {
        size_t n = 0;
        for (size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + 1)) {
            n++;
        }
        return n;
    };
    // The owners: every "<Cls>::HashState(" / "<Cls>::HashStatics(" that is a DEFINITION.
    std::set<std::string> stateOwners, staticsOwners;
    for (const auto& [raw, stripped] : src.code) {
        for (const char* fn : { "::HashState(", "::HashStatics(" }) {
            for (size_t p = stripped.find(fn); p != std::string::npos; p = stripped.find(fn, p + 1)) {
                size_t b = p;
                while (b > 0 && IsIdentChar(stripped[b - 1])) {
                    b--;
                }
                const std::string cls = stripped.substr(b, p - b);
                if (cls == "oracle") {
                    continue; // oracle::HashState(FieldSink*) is the walk itself (it calls kFns), a namespace, not an owner
                }
                const std::string site = cls + std::string(fn).substr(0, std::strlen(fn) - 1);
                if (!cls.empty() && FindDefinition(stripped, site).first != std::string::npos) {
                    (std::strcmp(fn, "::HashState(") == 0 ? stateOwners : staticsOwners).insert(cls);
                }
            }
        }
    }
    std::map<std::string, std::string> base;
    for (const SrcClass& c : src.engineClasses) {
        if (!c.bases.empty()) {
            base[c.name] = c.bases[0];
        }
    }
    std::map<std::string, const oracle::HashDispatch*> roots;
    for (const oracle::HashDispatch& d : oracle::kHashDispatch) {
        roots[d.root] = &d;
        const std::string b = body(d.site);
        const size_t n = count(b, squash(d.call));
        if (n != 1) {
            std::fprintf(stderr, "  dispatch %s: \"%s\" appears %zu times in %s (want 1)\n", d.root, d.call, n, d.site);
        }
        CHECK(n == 1);
    }
    for (const std::string& cls : stateOwners) {
        std::string c = cls;
        int depth = 0;
        while (roots.count(c) == 0 && base.count(c) != 0 && depth++ < 16) {
            c = base[c];
        }
        if (roots.count(c) == 0) {
            std::fprintf(stderr, "  %s::HashState is reached by no kHashDispatch row\n", cls.c_str());
        }
        CHECK(roots.count(c) == 1);
        // An override of a class whose own HashState is DEFINED must call it (or the base's members drop out).
        std::string b = base.count(cls) != 0 ? base[cls] : "";
        depth = 0;
        while (!b.empty() && stateOwners.count(b) == 0 && depth++ < 16) {
            b = base.count(b) != 0 ? base[b] : "";
        }
        if (!b.empty()) {
            const size_t n = count(body(cls + "::HashState"), b + "::HashState(h)");
            if (n != 1) {
                std::fprintf(stderr, "  %s::HashState calls %s::HashState(h) %zu times (want 1)\n", cls.c_str(),
                             b.c_str(), n);
            }
            CHECK(n == 1);
        }
    }
    const std::string world = body("World::HashState");
    for (const std::string& cls : staticsOwners) {
        const size_t n = count(world, cls + "::HashStatics(h)");
        if (n != 1) {
            std::fprintf(stderr, "  %s::HashStatics is called %zu times in World::HashState (want 1)\n", cls.c_str(), n);
        }
        CHECK(n == 1);
    }
    // kFns: one defined Hash<Group> per kGroupNames entry, in order.
    std::vector<std::string> fns;
    for (const auto& [raw, stripped] : src.code) {
        const size_t p = stripped.find("kFns[kGroupCount]");
        if (p == std::string::npos) {
            continue;
        }
        const size_t open = stripped.find('{', p);
        const size_t close = open == std::string::npos ? std::string::npos : MatchingClose(stripped, open);
        if (close != std::string::npos) {
            fns = Idents(stripped.substr(open + 1, close - open - 1));
        }
    }
    CHECK(fns.size() == (size_t) oracle::kGroupCount);
    for (size_t i = 0; i < fns.size() && i < (size_t) oracle::kGroupCount; i++) {
        std::string g = fns[i].rfind("Hash", 0) == 0 ? fns[i].substr(4) : "";
        std::transform(g.begin(), g.end(), g.begin(), [](unsigned char ch) { return (char) std::tolower(ch); });
        const bool named = g == oracle::kGroupNames[i];
        const bool defined = !body(fns[i]).empty();
        if (!named || !defined) {
            std::fprintf(stderr, "  kFns[%zu] = %s: %s\n", i, fns[i].c_str(),
                         !named ? "does not name its group" : "has no definition");
        }
        CHECK(named && defined);
    }
    // Positive control (measured at ff029646c): 34 classes with HashStatics, more than 50 with HashState.
    CHECK(staticsOwners.size() >= 34);
    CHECK(stateOwners.size() > 50);
    CHECK(stateOwners.count("World") == 1 && stateOwners.count("ATruck") == 1 && staticsOwners.count("ABoat") == 1);
}

static int print_cglobals() {
    const CGlobalsSource src = ScanCGlobalsSource();
    for (const CDef& d : src.defs) {
        std::printf("%s\t%s\t%s\n", d.file.c_str(), d.symbol.c_str(), d.where.c_str());
    }
    for (const std::string& u : src.list.unresolved) {
        std::printf("#unresolved %s\n", u.c_str());
    }
    for (const CMacroUse& m : src.macros) {
        std::printf("#macro %s %s\n", m.name.c_str(), m.where.c_str());
    }
    size_t inc = 0;
    for (const std::string& f : src.list.files) {
        inc += f.size() > 6 && f.compare(f.size() - 6, 6, ".inc.c") == 0;
    }
    std::printf("#files %zu (c %zu, inc.c %zu, headers %zu) definitions %zu macro-statements %zu\n", src.list.files.size(),
                src.list.files.size() - inc - src.list.headers, inc, src.list.headers, src.defs.size(), src.macros.size());
    return 0;
}

// Decision 3's liveness gates (tower condition, 2026-10-27): every owner whose pool CONTENTS the cglobals walk hashes
// (PutPoolOwner / PutPathOwners / PutVehiclePathOwner with a quoted name, read from the generated TU's source text) has
// exactly one kPoolGates row, and every row names such an owner — so no gate can go missing or stale silently.
static void test_pool_gates() {
    const std::string tu =
        ReadFile(std::filesystem::path(ORACLE_SOURCE_DIR) / "port" / "oracle" / "OracleCGlobalsHash.cpp");
    std::set<std::string> owners;
    for (const char* call : { "PutPoolOwner(h, \"", "PutPathOwners(h, \"", "PutVehiclePathOwner(h, \"" }) {
        for (size_t p = tu.find(call); p != std::string::npos; p = tu.find(call, p + 1)) {
            const size_t b = p + std::strlen(call), e = tu.find('"', b);
            if (e != std::string::npos && e > b) {
                owners.insert(tu.substr(b, e - b));
            }
        }
    }
    // Positive control: the probe sees the walk's owners at all.
    CHECK(owners.size() >= 10 && owners.count("gCollisionMesh") == 1 && owners.count("gTrackPaths") == 1);
    std::map<std::string, int> rows;
    for (const oracle::PoolGate& g : oracle::kPoolGates) {
        rows[g.owner]++;
        CHECK(g.states != 0 && g.setup != nullptr && std::strlen(g.setup) > 0);
    }
    for (const std::string& o : owners) {
        if (rows[o] != 1) {
            std::fprintf(stderr, "  pool owner %s has %d kPoolGates rows (want 1)\n", o.c_str(), rows[o]);
        }
        CHECK(rows[o] == 1);
    }
    for (const auto& [o, n] : rows) {
        if (owners.count(o) == 0) {
            std::fprintf(stderr, "  stale kPoolGates row %s: no content owner of that name in the walk\n", o.c_str());
        }
        CHECK(owners.count(o) == 1);
    }
}

// The C++ global rows (FASE 1.4c.1 e). Their source of truth is the IR sweep, so this is a staleness check, not
// coverage: each row's file exists and still names the identifier (a src/port/ui row may name a static that one of
// that directory's headers defines and the file includes), no (file, symbol) is in two rows, and each hashed row is
// put by name in the generated cglobals walk.
static void test_cpp_global_rows() {
    namespace fs = std::filesystem;
    const fs::path src(ORACLE_SOURCE_DIR);
    std::string uiHeaders;
    for (const auto& e : fs::directory_iterator(src / "port" / "ui")) {
        if (e.path().extension() == ".h") {
            uiHeaders += ReadFile(e.path());
        }
    }
    // HMAS.cpp compiles miniaudio's implementation, so its globals are defined in that header.
    const std::string miniaudio = ReadFile(src / ".." / "include" / "audio" / "miniaudio.h");
    auto ident = [](std::string s) { // "A::f()::x (.1)" -> "x"
        if (const size_t sp = s.find(" ("); sp != std::string::npos) {
            s = s.substr(0, sp);
        }
        const size_t c = s.rfind("::");
        return c == std::string::npos ? s : s.substr(c + 2);
    };
    std::set<std::pair<std::string, std::string>> seen;
    size_t n = 0, stale = 0;
    auto check = [&](const oracle::CppGlobalRow& r) {
        n++;
        CHECK(seen.insert({ r.file, r.symbol }).second);
        CHECK(r.rule != nullptr && std::strlen(r.rule) > 0);
        const fs::path p = src / ".." / r.file;
        const std::string text = fs::exists(p) ? ReadFile(p) : "";
        const std::string id = ident(r.symbol);
        const bool named = text.find(id) != std::string::npos ||
                           (std::string(r.file).rfind("src/port/ui/", 0) == 0 && uiHeaders.find(id) != std::string::npos) ||
                           (std::string(r.file) == "src/port/audio/HMAS.cpp" && miniaudio.find(id) != std::string::npos);
        if (!named && ++stale <= 10) {
            std::fprintf(stderr, "  stale C++ global row %s (%s)\n", r.symbol, r.file);
        }
        CHECK(named);
    };
    for (const auto& r : oracle::kCppGlobalsHashed) {
        check(r);
    }
    for (const auto& r : oracle::kCppGlobalsExcluded) {
        check(r);
    }
    CHECK(n >= 160); // positive control: the generated rows are there (167 at 1.4c)
    const std::string tu = ReadFile(src / "port" / "oracle" / "OracleCGlobalsHash.cpp");
    for (const auto& r : oracle::kCppGlobalsHashed) {
        const std::string put = std::string("put(h, \"") + r.symbol + "\", " + r.symbol + ")";
        if (tu.find(put) == std::string::npos) {
            std::fprintf(stderr, "  hashed C++ global %s is not put by name in OracleCGlobalsHash.cpp\n", r.symbol);
        }
        CHECK(tu.find(put) != std::string::npos);
    }
}

// The table and the walk (OracleCGlobalsHash.cpp) come from one decision list, but nothing else tied them: a row whose
// statement was dropped from the walk stayed GREEN (executor mutant O8, 2026-10-27). Every kCGlobalsHashed row that no
// older group hashes must be hashed by name in the walk — `ORACLE_CG(sym)` or a put under "sym".
static void test_cglobal_walk() {
    const std::string tu =
        ReadFile(std::filesystem::path(ORACLE_SOURCE_DIR) / "port" / "oracle" / "OracleCGlobalsHash.cpp");
    const size_t body = tu.find("void HashCGlobals(Hasher& h) {");
    CHECK(body != std::string::npos);
    const std::string walk = body == std::string::npos ? "" : tu.substr(body);
    size_t n = 0, missing = 0;
    for (const oracle::CGlobalRow& r : oracle::kCGlobalsHashed) {
        if (std::string(r.rule).rfind("group:", 0) == 0) {
            continue;
        }
        n++;
        const std::string s = r.symbol;
        const bool hashed = walk.find("ORACLE_CG(" + s + ")") != std::string::npos ||
                            walk.find("(h, \"" + s + "\"") != std::string::npos;
        if (!hashed && ++missing <= 10) {
            std::fprintf(stderr, "  kCGlobalsHashed row %s (%s) is not hashed by name in the walk\n", r.symbol, r.file);
        }
        CHECK(hashed);
    }
    CHECK(n >= 690); // positive control: the walk's rows are there (728 at 1.4c)
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.6 — replay-verify and the field dump. Expected values derived independently (python3 FNV-1a-64 / struct), never by
// the code under test.

static void test_hasher_string_sink() {
    // FINDING 1.6.0-A: the bytes went through the raw h.bytes(), so a sink saw only `.size`. Each byte is now a named u8 —
    // the SAME byte stream (python3: FNV-1a-64 over struct.pack('<Q', len) + bytes), so no hash changes.
    {
        oracle::Hasher plain;
        oracle::put(plain, "s", std::string("ab"));
        CHECK(plain.value() == 0x9c6001d328a94690ull);
        CHECK(plain.byteCount() == 10);
        oracle::Hasher empty;
        oracle::put(empty, "s", std::string());
        CHECK(empty.value() == 0xa8c7f832281a39c5ull);
        oracle::Hasher track;
        oracle::put(track, "ResourceName", std::string("mk:mario_raceway"));
        CHECK(track.value() == 0xf1b8c642a840954cull);
    }
    {
        RecordingSink sink;
        oracle::Hasher h(&sink);
        {
            oracle::Hasher::Scope w(h, "world");
            oracle::put(h, "ResourceName", std::string("a\xe9"));
        }
        oracle::Hasher plain;
        oracle::put(plain, "ResourceName", std::string("a\xe9"));
        CHECK(h.value() == plain.value()); // the sink never perturbs the hash
        CHECK(sink.fields.size() == 3);
        if (sink.fields.size() == 3) {
            CHECK(sink.fields[0].path == "world.ResourceName.size" && sink.fields[0].type == "u64" && sink.fields[0].bits == 2);
            CHECK(sink.fields[1].path == "world.ResourceName[0]" && sink.fields[1].type == "u8" && sink.fields[1].bits == 0x61);
            // A high byte is the byte, never a sign-extended char.
            CHECK(sink.fields[2].path == "world.ResourceName[1]" && sink.fields[2].type == "u8" && sink.fields[2].bits == 0xe9);
        }
    }
}

namespace {

const std::vector<std::string> kVerifyGroups11 = { "rng",     "race",    "players",    "controllers", "objects", "actors",
                                                   "oobjects", "cameras", "racearrays", "world",       "cglobals" };
const std::vector<std::string> kVerifyGroups9 = { "rng",     "race",     "players", "controllers", "objects",
                                                  "actors",  "oobjects", "cameras", "racearrays" };
const char* kVerifyMeta = "# build=t platform=macos-arm64 buildType=Release compiler=c binaryHash=0x0000000000000001\n";
constexpr size_t kPlayersIdx = 2, kObjectsIdx = 4; // positions in kVerifyGroups11 / kVerifyGroups9

// `v` holds one value per group, then `all` = FNV-1a-64 over the group values as LE u64 (oracle::Combine's rule).
void RecomputeAll(std::vector<uint64_t>& v) {
    oracle::Hasher h;
    for (size_t i = 0; i + 1 < v.size(); i++) {
        h.WriteU64(v[i]);
    }
    v.back() = h.value();
}

using Tweak = std::function<void(uint32_t, std::vector<uint64_t>&)>;

Tweak FlipFrom(size_t group, uint32_t from) {
    return [group, from](uint32_t it, std::vector<uint64_t>& v) {
        if (it >= from) {
            v[group] ^= 0xff;
            RecomputeAll(v);
        }
    };
}

// A synthetic `.mk64hash` v1 log: header, `n` data lines, `END n`. `tweak` may change any value of an iteration (the last
// slot is `all`); `end` replaces the END line (nullptr = "END n\n", "" = none); `meta` replaces the metadata lines.
std::string HashLogText(uint32_t n, const Tweak& tweak = nullptr, const char* end = nullptr,
                        const std::string& meta = kVerifyMeta, const std::vector<std::string>& groups = kVerifyGroups11) {
    std::string s = "MK64HASH 1\n" + meta + "# groups=";
    for (const std::string& g : groups) {
        s += g + ",";
    }
    s += "all\n";
    char tok[64];
    for (uint32_t it = 0; it < n; it++) {
        std::vector<uint64_t> v(groups.size() + 1);
        for (size_t g = 0; g < groups.size(); g++) {
            v[g] = 0x1000ull * (it + 1) + g;
        }
        RecomputeAll(v);
        if (tweak) {
            tweak(it, v);
        }
        s += std::to_string(it);
        for (size_t g = 0; g <= groups.size(); g++) {
            std::snprintf(tok, sizeof tok, " %s=%016llx", g < groups.size() ? groups[g].c_str() : "all",
                          (unsigned long long) v[g]);
            s += tok;
        }
        s += "\n";
    }
    s += end == nullptr ? "END " + std::to_string(n) + "\n" : std::string(end);
    return s;
}

struct VerifyOut {
    int rc;
    std::string out;
};

VerifyOut VerifyText(const std::string& a, const std::string& b) {
    std::istringstream sa(a);
    std::istringstream sb(b);
    std::ostringstream out;
    const int rc = oracle::VerifyStreams(sa, "A", sb, "B", out);
    return VerifyOut{ rc, out.str() };
}

VerifyOut VerifyPaths(const std::string& a, const std::string& b) {
    std::ostringstream out;
    const int rc = oracle::VerifyFiles(a.c_str(), b.c_str(), out);
    return VerifyOut{ rc, out.str() };
}

// Replaces the first `from` in `s`. The edit must apply: a no-op edit would test the unedited log.
std::string Replace1(std::string s, const std::string& from, const std::string& to) {
    const size_t p = s.find(from);
    CHECK(p != std::string::npos);
    if (p != std::string::npos) {
        s.replace(p, from.size(), to);
    }
    return s;
}

// Every `key=value` token reduced to `key=` (and a `# groups=` list to `# groups=`): two headers with the same keys in the
// same lines compare equal.
std::string KeysOnly(const std::string& text) {
    std::string out;
    bool skipping = false;
    for (char c : text) {
        if (skipping && c != ' ' && c != '\n') {
            continue;
        }
        skipping = false;
        out += c;
        if (c == '=') {
            skipping = true;
        }
    }
    return out;
}

std::string FirstLines(const std::string& s, int n) {
    size_t p = 0;
    for (int i = 0; i < n && p != std::string::npos; i++) {
        p = s.find('\n', p);
        if (p != std::string::npos) {
            p++;
        }
    }
    return p == std::string::npos ? s : s.substr(0, p);
}

} // namespace

static void test_verify_reader() {
    const std::string base = HashLogText(20);
    // Identical: nothing but the verdict.
    {
        const VerifyOut r = VerifyText(base, base);
        CHECK(r.rc == 0 && r.out == "IDENTICAL iters=20\n");
    }
    // The FIRST divergent iteration only: players from 17, objects too from 18 — no line about 18.
    {
        const std::string b = HashLogText(20, [](uint32_t it, std::vector<uint64_t>& v) {
            if (it >= 17) {
                v[kPlayersIdx] ^= 0xff;
            }
            if (it >= 18) {
                v[kObjectsIdx] ^= 0xff;
            }
            RecomputeAll(v);
        });
        const VerifyOut r = VerifyText(base, b);
        CHECK(r.rc == 1);
        // players at 17 = 0x1000 * 18 + 2 = 0x12002; B flips its low byte.
        CHECK(Contains(r.out, "DIVERGE iter=17 group=players a=0x0000000000012002 b=0x00000000000120fd\n"));
        CHECK(Contains(r.out, "DIVERGE_GROUPS 17 players all\n"));
        CHECK(!Contains(r.out, "iter=18") && !Contains(r.out, "DIVERGE_GROUPS 18") && !Contains(r.out, "IDENTICAL"));
    }
    // Two groups at the first divergent iteration: the first in `groups=` order is named; the list carries both + all.
    {
        const std::string b = HashLogText(20, [](uint32_t it, std::vector<uint64_t>& v) {
            if (it == 5) {
                v[kObjectsIdx] ^= 1;
                v[kPlayersIdx] ^= 1;
                RecomputeAll(v);
            }
        });
        const VerifyOut r = VerifyText(base, b);
        CHECK(r.rc == 1 && Contains(r.out, "DIVERGE iter=5 group=players ") &&
              Contains(r.out, "DIVERGE_GROUPS 5 players objects all\n") && !Contains(r.out, "NOTE"));
    }
    // Only `all` differs: a hasher bug, not a simulation difference.
    {
        const std::string b = HashLogText(20, [](uint32_t it, std::vector<uint64_t>& v) {
            if (it == 3) {
                v.back() ^= 1;
            }
        });
        const VerifyOut r = VerifyText(base, b);
        CHECK(r.rc == 1 && Contains(r.out, "DIVERGE iter=3 group=all ") && Contains(r.out, "DIVERGE_GROUPS 3 all\n") &&
              Contains(r.out, "NOTE all-only"));
    }
    // Unequal length over an identical common prefix is structural (D2): exit 2, the last common iteration named.
    {
        const VerifyOut r = VerifyText(base, HashLogText(18));
        CHECK(r.rc == 2 && Contains(r.out, "LENGTH a=20 b=18 last_common_iter=17\n") && !Contains(r.out, "IDENTICAL"));
        CHECK(Contains(VerifyText(HashLogText(18), base).out, "LENGTH a=18 b=20 last_common_iter=17\n"));
        const VerifyOut z = VerifyText(base, HashLogText(0));
        CHECK(z.rc == 2 && Contains(z.out, "LENGTH a=20 b=0 last_common_iter=none\n"));
    }
    // D2: a divergence inside the common prefix explains a length difference — LENGTH is information, the exit stays 1.
    {
        const VerifyOut r = VerifyText(base, HashLogText(18, FlipFrom(kPlayersIdx, 10)));
        CHECK(r.rc == 1 && Contains(r.out, "DIVERGE iter=10 group=players ") &&
              Contains(r.out, "LENGTH a=20 b=18 last_common_iter=17\n"));
    }
    // D6 (mutant M3): a divergence followed by a truncated tail is still invalid — 2 wins over 1.
    {
        const VerifyOut r = VerifyText(base, HashLogText(20, FlipFrom(kPlayersIdx, 10), ""));
        CHECK(r.rc == 2 && Contains(r.out, "DIVERGE iter=10 ") && Contains(r.out, "reason=truncated"));
    }
    // ... and so is a malformed line in the LONGER log's tail, read after the shorter one ended (no LENGTH line then: the
    // count of a broken log is not a length).
    {
        const std::string a = Replace1(base, "\n19 rng=", "\n19 rng=0x");
        const VerifyOut r = VerifyText(a, HashLogText(18, FlipFrom(kPlayersIdx, 10)));
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=A line=23 reason=bad-hex rng\n") && !Contains(r.out, "LENGTH"));
    }
    // Truncation: a line cut mid-way (no '\n'); whole lines and no END; a cut END line.
    {
        const std::string cut = base.substr(0, base.find("\n19 rng=") + 30);
        VerifyOut r = VerifyText(base, cut);
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=B line=23 reason=truncated\n"));
        r = VerifyText(base, HashLogText(20, nullptr, ""));
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=B line=23 reason=truncated no-END\n"));
        r = VerifyText(base, Replace1(base, "END 20\n", "END 20"));
        CHECK(r.rc == 2 && Contains(r.out, "line=24 reason=truncated\n"));
        r = VerifyText(base, "MK64HASH 1");
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=B line=1 reason=truncated\n"));
    }
    // Strict tokens: exactly 16 lowercase hex digits, no prefix (iteration 0's rng is 0x1000, line 4).
    for (const char* bad : { "rng=0x0000000000001000", "rng=000000000000100A", "rng=000000000001000", "rng=00000000000010000",
                             "rng=-000000000001000", "rng=" }) {
        const VerifyOut r = VerifyText(base, Replace1(base, "rng=0000000000001000", bad));
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=B line=4 reason=bad-hex rng\n"));
    }
    {
        VerifyOut r = VerifyText(base, Replace1(base, " race=0000000000001001", ""));
        CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=expected-group race"));
        r = VerifyText(base, Replace1(base, "rng=0000000000001000 race=0000000000001001",
                                      "race=0000000000001001 rng=0000000000001000"));
        CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=expected-group rng"));
        r = VerifyText(base, Replace1(base, "\n1 rng=", " extra=0000000000000000\n1 rng="));
        CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=extra-token"));
        // Single spaces only — named as such (mutant M16: without the rule, other checks still refuse the line, under a
        // reason that hides the cause).
        r = VerifyText(base, Replace1(base, "rng=0000000000001000 ", "rng=0000000000001000  "));
        CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=bad-spacing\n"));
        r = VerifyText(base, Replace1(base, "\n0 rng=", "\n 0 rng="));
        CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=bad-spacing\n"));
        r = VerifyText(base, Replace1(base, "\n1 rng=", " \n1 rng="));
        CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=bad-spacing\n"));
    }
    // Iterations: from 0, +1 per line, decimal digits only.
    {
        VerifyOut r = VerifyText(base, Replace1(base, "\n5 rng=", "\n6 rng="));
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=B line=9 reason=iteration-gap expected=5 got=6\n"));
        r = VerifyText(base, Replace1(base, "\n0 rng=", "\n1 rng="));
        CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=iteration-gap expected=0 got=1\n"));
        for (const char* bad : { "-1", "+0", "0x0", "4294967296", "18446744073709551616", "a" }) {
            r = VerifyText(base, Replace1(base, "\n0 rng=", std::string("\n") + bad + " rng="));
            CHECK(r.rc == 2 && Contains(r.out, "line=4 reason=bad-iteration"));
        }
    }
    // END: the count of data lines, the last line; nothing but blank lines after it.
    {
        VerifyOut r = VerifyText(base, Replace1(base, "END 20\n", "END 19\n"));
        CHECK(r.rc == 2 && Contains(r.out, "line=24 reason=end-count\n"));
        r = VerifyText(base, Replace1(base, "END 20\n", "END 20x\n"));
        CHECK(r.rc == 2 && Contains(r.out, "reason=end-count"));
        r = VerifyText(base, base + "20 rng=0000000000000000\n");
        CHECK(r.rc == 2 && Contains(r.out, "line=25 reason=data-after-end\n"));
        r = VerifyText(base, base + "\n\n");
        CHECK(r.rc == 0);
    }
    // A line longer than any writer produces (also what a binary file passed by mistake looks like).
    {
        const VerifyOut r = VerifyText(base, Replace1(base, "\n3 rng=", "\n" + std::string(5000, '9') + "\n3 rng="));
        CHECK(r.rc == 2 && Contains(r.out, "line=7 reason=line-too-long"));
    }
    // Header.
    {
        VerifyOut r = VerifyText(base, "");
        CHECK(r.rc == 2 && r.out == "MALFORMED file=B line=1 reason=empty\n");
        r = VerifyText("", "");
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=A line=1 reason=empty\n") &&
              Contains(r.out, "MALFORMED file=B line=1 reason=empty\n")); // both reported
        r = VerifyText(base, Replace1(base, "MK64HASH 1\n", "MK64HASH 2\n"));
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=B line=1 reason=bad-header\n"));
        r = VerifyText(base, std::string("MK64REC1\x01\x00\x00\x00\xff\xfe", 14));
        CHECK(r.rc == 2 && Contains(r.out, "reason=bad-header"));
        const std::string noGroups = Replace1(base, "# groups=", "# nogroups=");
        r = VerifyText(base, noGroups);
        CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=B line=4 reason=no-groups-line\n"));
        r = VerifyText(base, Replace1(base, "# groups=rng,", "# groups=rng,,"));
        CHECK(r.rc == 2 && Contains(r.out, "reason=bad-groups"));
        r = VerifyText(base, Replace1(base, "# groups=rng,race,", "# groups=rng,rng,"));
        CHECK(r.rc == 2 && Contains(r.out, "reason=bad-groups"));
        r = VerifyText(base, Replace1(base, "# groups=", "# groups=rng,all\n# groups="));
        CHECK(r.rc == 2 && Contains(r.out, "reason=bad-groups"));
        r = VerifyText(base, HashLogText(20, nullptr, nullptr, kVerifyMeta, kVerifyGroups9));
        CHECK(r.rc == 2 &&
              Contains(r.out, "GROUPS a=rng,race,players,controllers,objects,actors,oobjects,cameras,racearrays,world,cglobals,all "
                              "b=rng,race,players,controllers,objects,actors,oobjects,cameras,racearrays,all\n"));
        r = VerifyText(HashLogText(0), HashLogText(0));
        CHECK(r.rc == 2 && Contains(r.out, "reason=no-data") && !Contains(r.out, "IDENTICAL"));
        r = VerifyText(base, Replace1(base, "END 20\n", ""));
        CHECK(r.rc == 2 && Contains(r.out, "reason=truncated no-END"));
        // Metadata needs no particular count or content: zero lines, or a line with tokens that are not key=value.
        r = VerifyText(HashLogText(20, nullptr, nullptr, ""), HashLogText(20, nullptr, nullptr, "# just a comment\n"));
        CHECK(r.rc == 0 && r.out == "IDENTICAL iters=20\n");
    }
    // CRLF line ends: the writer is LF-only, but a checkout with autocrlf must not turn a match into a failure.
    {
        std::string crlf;
        for (char c : base) {
            crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
        }
        CHECK(VerifyText(base, crlf).rc == 0);
        CHECK(VerifyText(crlf, crlf).out == "IDENTICAL iters=20\n");
    }
    // META: informational, on the union of keys (D3), never an exit cause, never masking a divergence.
    {
        const std::string dbg = "# build=t platform=macos-arm64 buildType=Debug compiler=c binaryHash=0x0000000000000001\n";
        VerifyOut r = VerifyText(base, HashLogText(20, nullptr, nullptr, dbg));
        CHECK(r.rc == 0 && r.out == "META buildType a=Release b=Debug\nIDENTICAL iters=20\n");
        const std::string writer = std::string(kVerifyMeta) +
                                   "# writerBuild=t writerPlatform=macos-arm64 writerBuildType=Release writerCompiler=c "
                                   "writerBinaryHash=0x00000000000000ff\n";
        // S2: the writer line on one side only, either way; on both; on neither (every 1.4b / 1.4c log).
        r = VerifyText(base, HashLogText(20, nullptr, nullptr, writer));
        CHECK(r.rc == 0 && Contains(r.out, "META writerBinaryHash a=- b=0x00000000000000ff\n") &&
              Contains(r.out, "META writerBuild a=- b=t\n") && Contains(r.out, "IDENTICAL iters=20\n"));
        r = VerifyText(HashLogText(20, nullptr, nullptr, writer), base);
        CHECK(r.rc == 0 && Contains(r.out, "META writerBinaryHash a=0x00000000000000ff b=-\n"));
        r = VerifyText(HashLogText(20, nullptr, nullptr, writer), HashLogText(20, nullptr, nullptr, writer));
        CHECK(r.rc == 0 && r.out == "IDENTICAL iters=20\n");
        r = VerifyText(base, HashLogText(20, FlipFrom(kPlayersIdx, 7), nullptr, dbg));
        CHECK(r.rc == 1 && Contains(r.out, "META buildType a=Release b=Debug\n") && Contains(r.out, "DIVERGE iter=7 "));
    }
}

static void test_verify_fixtures() {
    const std::string fx = ORACLE_FIXTURES_DIR;
    auto path = [&](const char* n) { return fx + "/" + n + ".mk64hash"; };
    VerifyOut r = VerifyPaths(path("verify-identical-a"), path("verify-identical-b"));
    CHECK(r.rc == 0 && r.out == "IDENTICAL iters=20\n");
    r = VerifyPaths(path("verify-diverge-17-players-a"), path("verify-diverge-17-players-b"));
    CHECK(r.rc == 1);
    // python3: fnv(b"17:players"), fnv(b"B17:players") — the generator's values for iteration 17.
    CHECK(Contains(r.out, "DIVERGE iter=17 group=players a=0x1e853722569db05d b=0x9f66d4b98a26573d\n"));
    CHECK(Contains(r.out, "DIVERGE_GROUPS 17 players all\n"));
    CHECK(!Contains(r.out, "iter=18") && !Contains(r.out, "DIVERGE_GROUPS 18"));
    r = VerifyPaths(path("verify-identical-a"), path("verify-truncated"));
    CHECK(r.rc == 2 && Contains(r.out, "line=25 reason=truncated\n"));
    // The 9-group pair: the count is read from `# groups=`, never assumed; and 11 against 9 is a GROUPS mismatch.
    r = VerifyPaths(path("verify-9group-diverge-17-players-a"), path("verify-9group-diverge-17-players-b"));
    CHECK(r.rc == 1 && Contains(r.out, "DIVERGE iter=17 group=players ") && Contains(r.out, "DIVERGE_GROUPS 17 players all\n"));
    r = VerifyPaths(path("verify-identical-a"), path("verify-9group-diverge-17-players-a"));
    CHECK(r.rc == 2 && Contains(r.out, "GROUPS a=") && Contains(r.out, ",cglobals,all b=") && Contains(r.out, ",racearrays,all\n"));
    // Same file (also spelled differently), a missing file, a directory, an unreadable file.
    r = VerifyPaths(path("verify-identical-a"), path("verify-identical-a"));
    CHECK(r.rc == 2 && Contains(r.out, "reason=same-file"));
    r = VerifyPaths(path("verify-identical-a"), fx + "/./verify-identical-a.mk64hash");
    CHECK(r.rc == 2 && Contains(r.out, "reason=same-file"));
    r = VerifyPaths(path("verify-identical-a"), "/nonexistent-dir/nonexistent.mk64hash");
    CHECK(r.rc == 2 && Contains(r.out, "MALFORMED file=/nonexistent-dir/nonexistent.mk64hash reason=cannot-open"));
    r = VerifyPaths(fx, path("verify-identical-a"));
    CHECK(r.rc == 2 && Contains(r.out, "reason=cannot-open"));
    {
        const auto locked = TempPath("verify-locked.mk64hash");
        std::filesystem::copy_file(path("verify-identical-b"), locked);
        std::error_code ec;
        std::filesystem::permissions(locked, std::filesystem::perms::none, ec);
        const bool unreadable = !std::ifstream(locked); // false when running as root: then the case cannot be built
        if (unreadable) {
            r = VerifyPaths(path("verify-identical-a"), locked.string());
            CHECK(r.rc == 2 && Contains(r.out, "reason=cannot-open"));
        } else {
            std::fprintf(stderr, "NOTE test_verify_fixtures: a mode-000 file is readable here (root?) — case skipped\n");
        }
        std::filesystem::permissions(locked, std::filesystem::perms::owner_all, ec);
    }
    // The fixtures are the format the writer emits, key for key and line for line — a verifier tested against a format
    // nobody writes is a green test about nothing.
    {
        const std::string fixtureHead = FirstLines(ReadFile(path("verify-identical-a")), 5);
        const std::string writerHead = oracle::FormatHashLogHeader(SampleHeader());
        CHECK(KeysOnly(fixtureHead) == KeysOnly(writerHead));
        CHECK(Contains(fixtureHead, "\n# groups=rng,race,players,controllers,objects,actors,oobjects,cameras,racearrays,world,"
                                    "cglobals,all\n"));
        CHECK(Contains(writerHead, "\n# groups=rng,race,players,controllers,objects,actors,oobjects,cameras,racearrays,world,"
                                   "cglobals,all\n"));
    }
}

static void test_verify_cli() {
    OracleConfig cfg;
    // D5: decimal digits only, canonical (1.3 parsed base 0, so `0x11` read as 17 and `017` as 15).
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-dump-at", "17" }, cfg) == -1 && cfg.dumpAtIteration == 17);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-dump-at", "0" }, cfg) == -1 && cfg.dumpAtIteration == 0);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-dump-at", "2147483647" }, cfg) == -1 && cfg.dumpAtIteration == 2147483647);
    for (const char* bad : { "0x11", "017", "-1", "+5", "17x", "abc", "", "2147483648", "1e3", " 5", "5 " }) {
        CHECK(Parse({ "--oracle-replay", "r", "--oracle-dump-at", bad }, cfg) == 2);
    }
    // It needs a run to dump, and never rides a no-window mode.
    CHECK(Parse({ "--oracle-dump-at", "17" }, cfg) == 2);
    const std::string fx = ORACLE_FIXTURES_DIR;
    const std::string a = fx + "/verify-identical-a.mk64hash";
    const std::string b = fx + "/verify-identical-b.mk64hash";
    CHECK(Parse({ "--oracle-verify", a, b, "--oracle-dump-at", "3" }, cfg) == 2);
    CHECK(Parse({ "--oracle-dump-at", "3", "--oracle-verify", a, b }, cfg) == 2);
    CHECK(Parse({ "--oracle-verify", a, b }, cfg) == 0); // the control: the same pair alone is valid
    // --oracle-verify takes exactly two files.
    CHECK(Parse({ "--oracle-verify" }, cfg) == 2);
    CHECK(Parse({ "--oracle-verify", a }, cfg) == 2);
}

static void test_dump_format() {
    using oracle::FormatDumpValue;
    CHECK(FormatDumpValue("f32", 0x80000000ull) == "f32 0x80000000 -0");
    CHECK(FormatDumpValue("f32", 0x7fc00000ull) == "f32 0x7fc00000 nan");
    CHECK(FormatDumpValue("f32", 0xffc00001ull) == "f32 0xffc00001 nan"); // sign + payload stay in the hex
    CHECK(FormatDumpValue("f32", 0x7f800000ull) == "f32 0x7f800000 inf");
    CHECK(FormatDumpValue("f32", 0xff800000ull) == "f32 0xff800000 -inf");
    CHECK(FormatDumpValue("f32", 0x3fc00000ull) == "f32 0x3fc00000 1.5");
    CHECK(FormatDumpValue("f32", 0x43a1c000ull) == "f32 0x43a1c000 323.5");
    CHECK(FormatDumpValue("f32", 0x3eaaaaabull) == "f32 0x3eaaaaab 0.333333343"); // %.9g round-trips an f32 (python3)
    CHECK(FormatDumpValue("f64", 0x3fb999999999999aull) == "f64 0x3fb999999999999a 0.10000000000000001");
    CHECK(FormatDumpValue("f64", 0x8000000000000000ull) == "f64 0x8000000000000000 -0");
    CHECK(FormatDumpValue("s16", 0xfffeull) == "s16 0xfffe -2");
    CHECK(FormatDumpValue("s32", 0xffffffffull) == "s32 0xffffffff -1"); // the walk zero-extends signed values (1.4c dumps)
    CHECK(FormatDumpValue("s8", 0x80ull) == "s8 0x80 -128");
    CHECK(FormatDumpValue("s8", 0x7full) == "s8 0x7f 127");
    CHECK(FormatDumpValue("u8", 0x41ull) == "u8 0x41 65");
    CHECK(FormatDumpValue("u16", 0xfffeull) == "u16 0xfffe 65534");
    CHECK(FormatDumpValue("u32", 0xffffffffull) == "u32 0xffffffff 4294967295");
    CHECK(FormatDumpValue("u64", 0xffffffffffffffffull) == "u64 0xffffffffffffffff 18446744073709551615");
    CHECK(FormatDumpValue("x9", 5) == "x9 0x0000000000000005 ?"); // an unknown tag: raw bits, never a guessed decimal
    // A decimal-comma locale (Windows: setlocale ".UTF8" + the user's locale, Game.cpp:1034) must not reach the dump.
    const char* current = std::setlocale(LC_NUMERIC, nullptr);
    const std::string saved = current != nullptr ? current : "C";
    bool comma = false;
    for (const char* loc : { "de_DE.UTF-8", "de_DE", "fr_FR.UTF-8", "German_Germany.1252" }) {
        if (std::setlocale(LC_NUMERIC, loc) != nullptr) {
            char probe[16];
            std::snprintf(probe, sizeof probe, "%.1f", 1.5);
            comma = std::strcmp(probe, "1,5") == 0; // positive control: this locale really prints a comma
            if (comma) {
                break;
            }
        }
    }
    if (comma) {
        CHECK(FormatDumpValue("f32", 0x3fc00000ull) == "f32 0x3fc00000 1.5");
        CHECK(FormatDumpValue("f64", 0x3fb999999999999aull) == "f64 0x3fb999999999999a 0.10000000000000001");
    } else {
        std::fprintf(stderr, "NOTE test_dump_format: no decimal-comma locale on this host — the locale case did not run\n");
    }
    std::setlocale(LC_NUMERIC, saved.c_str());
}

static void test_dump_file() {
    // dump-N.txt beside the hash log; the current directory when the log path has no directory part.
    CHECK(std::filesystem::path(oracle::DumpPathFor("/tmp/r1/r.mk64hash", 200)) ==
          std::filesystem::path("/tmp/r1") / "dump-200.txt");
    CHECK(oracle::DumpPathFor("r.mk64hash", 7) == "dump-7.txt");
    // A synthetic walk through the dump's sink: the walk's own paths, and the hash of the same walk without a sink.
    const auto p = TempPath("dump-walk.txt");
    {
        oracle::DumpFile d;
        CHECK(d.open(p.string()) && d.isOpen());
        oracle::FieldSink* sink = d.begin(17, "replay");
        CHECK(sink != nullptr);
        oracle::Hasher h(sink);
        const float pos[3] = { 1.0f, -0.0f, 323.5f };
        {
            oracle::Hasher::Scope s(h, "p");
            oracle::Hasher::Scope e(h, (size_t) 2);
            oracle::put(h, "pos", pos);
        }
        oracle::put(h, "top", (int16_t) -2);
        oracle::Hasher plain;
        oracle::put(plain, "pos", pos);
        oracle::put(plain, "top", (int16_t) -2);
        CHECK(h.value() == plain.value()); // the sink never perturbs the hash
        CHECK(d.finish("17 rng=0000000000000000 all=0000000000000000\n"));
        CHECK(!d.isOpen());
        CHECK(d.begin(18, "replay") == nullptr); // closed: never a write into nothing
    }
    CHECK(ReadFile(p) == "#mk64dump v1 iter=17 mode=replay\n"
                         "p[2].pos[0] = f32 0x3f800000 1\n"
                         "p[2].pos[1] = f32 0x80000000 -0\n"
                         "p[2].pos[2] = f32 0x43a1c000 323.5\n"
                         "top = s16 0xfffe -2\n"
                         "#fields 4\n"
                         "#hashline 17 rng=0000000000000000 all=0000000000000000\n");
    // Never reached: a trailer naming the last iteration (none when no line was written), and the file is closed.
    {
        const auto q = TempPath("dump-not-reached.txt");
        oracle::DumpFile d;
        CHECK(d.open(q.string()));
        CHECK(d.notReached(1440) && !d.isOpen());
        CHECK(ReadFile(q) == "#not-reached last_iteration=1440\n");
        const auto q0 = TempPath("dump-not-reached-0.txt");
        oracle::DumpFile d0;
        CHECK(d0.open(q0.string()) && d0.notReached(-1));
        CHECK(ReadFile(q0) == "#not-reached last_iteration=none\n");
    }
    // finish() without begin(): refused.
    {
        const auto q = TempPath("dump-no-begin.txt");
        oracle::DumpFile d;
        CHECK(d.open(q.string()));
        CHECK(!d.finish("0 all=0000000000000000\n"));
        CHECK(d.notReached(-1));
    }
    // An unwritable directory: refused with the path (Oracle_Abort prints it, exit 4).
    {
        oracle::DumpFile d;
        const auto bad = std::filesystem::temp_directory_path() / "mk64-no-such-dir" / "dump-3.txt";
        CHECK(!d.open(bad.string()) && Contains(d.lastError, bad.string().c_str()) && !d.isOpen());
        CHECK(d.begin(3, "record") == nullptr);
    }
}

// FINDING 1.6-B: sMenuTextureMap / sMenuTextureEntries / sMenuTextureListIndex (and D_8018DEE0[].menuTextureIndex, a copy
// of the count) are the menu's texture upload/dedup cache. Its content is a function of what was DRAWN, and GAME_SELECT
// draws SPAGHETTI_VERSION (menu_items.c:6329): two builds of one commit range replaying one recording differed in
// `cglobals` from v4b iteration 905 to the end with every other group identical, and forcing 1.4c's version string made
// them identical. Render-only by its readers: excluded with the reader proof, never hashed again.
static void test_menu_texture_cache_excluded() {
    const char* cache[] = { "sMenuTextureEntries", "sMenuTextureListIndex", "sMenuTextureMap" };
    for (const char* s : cache) {
        bool hashed = false;
        for (const oracle::CGlobalRow& r : oracle::kCGlobalsHashed) {
            hashed = hashed || std::strcmp(r.symbol, s) == 0;
        }
        bool renderOnly = false;
        for (const oracle::CGlobalRow& r : oracle::kCGlobalsExcluded) {
            renderOnly = renderOnly || (std::strcmp(r.symbol, s) == 0 && std::string(r.rule).rfind("render-only:", 0) == 0 &&
                                        Contains(r.rule, "menu_items.c:"));
        }
        if (hashed || !renderOnly) {
            std::fprintf(stderr, "  %s: hashed=%d render-only row with menu_items.c lines=%d\n", s, hashed, renderOnly);
        }
        CHECK(!hashed && renderOnly);
    }
    const std::string src = ORACLE_SOURCE_DIR;
    const std::string walk = ReadFile(src + "/port/oracle/OracleCGlobalsHash.cpp");
    CHECK(Contains(walk, "ORACLE_CG(D_8018DEE0)")); // positive control: the probe reads the walk
    CHECK(!Contains(walk, "ORACLE_CG(sMenuTexture"));
    const std::string put = ReadFile(src + "/port/oracle/OracleCGlobalsPut.h");
    const size_t at = put.find("#define ORACLE_D8018DEE0_FIELDS(F)");
    const std::string fields = at == std::string::npos ? "" : put.substr(at, put.find('\n', at) - at);
    CHECK(Contains(fields, "F(sequenceIndex)")); // positive control: the probe found the field list
    CHECK(!Contains(fields, "menuTextureIndex"));
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.6 should-fix S3, carried into the next sub-phase that touches the suite. B is self-consistent (its data tokens
// follow its own header), so only comparing the lists by NAME and ORDER refuses it: compared by index, A and B hold equal
// values and would read IDENTICAL (the tower's mutant T4). 1.4b's W10 swapped world / racearrays exactly so.
static void test_verify_groups_order() {
    std::vector<std::string> swapped = kVerifyGroups11;
    std::swap(swapped[8], swapped[9]);
    CHECK(swapped[8] == "world" && swapped[9] == "racearrays"); // the swap applied
    const std::string a = HashLogText(20);
    const std::string b = HashLogText(20, nullptr, nullptr, kVerifyMeta, swapped);
    const VerifyOut r = VerifyText(a, b);
    CHECK(r.rc == 2 && !Contains(r.out, "IDENTICAL"));
    CHECK(Contains(r.out, "GROUPS a=rng,race,players,controllers,objects,actors,oobjects,cameras,racearrays,world,cglobals,all "
                          "b=rng,race,players,controllers,objects,actors,oobjects,cameras,world,racearrays,cglobals,all\n"));
    CHECK(VerifyText(b, b).rc == 0); // control: B alone is a valid log
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.7 — the seed write at setup_race.

static void test_setup_race_decisions() {
    using namespace oracle;
    const std::vector<uint32_t> cup{ 412, 9120, 17311, 25600 }; // a 4-race cup
    SetupRaceInput base;
    base.iteration = 412;
    base.recordSeed = 0x1234;
    base.headerSeed = 0x1234;
    base.recordedIterations = &cup;

    // Off: nothing at all — the vanilla seed carries over from the menus.
    SetupRaceDecision d = DecideSetupRace(base);
    CHECK(!d.writeSeed && !d.appendEvent && !d.fatal && !d.legacy && d.reason.empty());

    // Record: the configured seed (not the header's: they are equal in a real run, so the test tells them apart), an event.
    SetupRaceInput r = base;
    r.mode = OracleMode::Record;
    r.recordSeed = 0x0bad;
    r.seedOverride = 0x4321; // replay-only (the CLI refuses it in a recording): the decision must not read it
    d = DecideSetupRace(r);
    CHECK(d.writeSeed && d.seed == 0x0bad && d.appendEvent && !d.fatal && !d.legacy);
    // …with --oracle-no-seed-write: neither the write nor the event, so the recording replays as legacy.
    r.seedWriteOff = true;
    d = DecideSetupRace(r);
    CHECK(!d.writeSeed && !d.appendEvent && !d.fatal);

    // Replay: the HEADER seed, no event; the k-th call is matched against the k-th SETUP_RACE event.
    SetupRaceInput p = base;
    p.mode = OracleMode::Replay;
    p.headerSeed = 0x0bad;
    d = DecideSetupRace(p);
    CHECK(d.writeSeed && d.seed == 0x0bad && !d.appendEvent && !d.fatal && !d.legacy);
    p.ordinal = 3;
    p.iteration = 25600;
    d = DecideSetupRace(p);
    CHECK(d.writeSeed && d.seed == 0x0bad && !d.fatal);
    for (uint32_t wrong : { 25601u, 25599u, 0u }) { // later, earlier, and the startup iteration
        p.iteration = wrong;
        d = DecideSetupRace(p);
        const std::string replayIter = "replay iteration=" + std::to_string(wrong);
        CHECK(d.fatal && !d.writeSeed && Contains(d.reason, "SETUP_RACE #3 ") &&
              Contains(d.reason, "recording iteration=25600") && Contains(d.reason, replayIter.c_str()));
    }
    p.ordinal = 4; // one race more than the recording holds
    p.iteration = 30000;
    d = DecideSetupRace(p);
    CHECK(d.fatal && !d.writeSeed && Contains(d.reason, "setup_race #4 ") && Contains(d.reason, "replay iteration 30000") &&
          Contains(d.reason, "recording has 4"));
    // Past the end of the recording (live pads): no check, and the header seed is still written.
    p.pastEndOfRecording = true;
    d = DecideSetupRace(p);
    CHECK(!d.fatal && d.writeSeed && d.seed == 0x0bad && !d.legacy);

    // Override: written instead of the header seed, at every race.
    SetupRaceInput o = base;
    o.mode = OracleMode::Replay;
    o.seedOverride = 0x4321;
    d = DecideSetupRace(o);
    CHECK(!d.fatal && d.writeSeed && d.seed == 0x4321);
    o.ordinal = 2;
    o.iteration = 17311;
    d = DecideSetupRace(o);
    CHECK(!d.fatal && d.writeSeed && d.seed == 0x4321);
    o.seedOverride = 0; // 0 is a value, not "none" (-1)
    d = DecideSetupRace(o);
    CHECK(!d.fatal && d.writeSeed && d.seed == 0);
    // …refused when it cannot differ from the recorded stream: the control would prove nothing.
    o.seedOverride = 0x1234;
    d = DecideSetupRace(o);
    CHECK(d.fatal && !d.writeSeed && Contains(d.reason, "stream-equivalent") && Contains(d.reason, "0x1234"));
    o.headerSeed = 0;
    o.seedOverride = kSeedAliasOfZero; // 22026 ≡ 0 (random_u16 resets it first)
    d = DecideSetupRace(o);
    CHECK(d.fatal && !d.writeSeed && Contains(d.reason, "0x560a"));
    o.headerSeed = kSeedAliasOfZero;
    o.seedOverride = 0;
    d = DecideSetupRace(o);
    CHECK(d.fatal && !d.writeSeed);
    CHECK(StreamEquivalent(0, 22026) && StreamEquivalent(22026, 0) && StreamEquivalent(0x1234, 0x1234));
    CHECK(!StreamEquivalent(0x1234, 0x4321) && !StreamEquivalent(1, 22027) && !StreamEquivalent(0, 1) &&
          !StreamEquivalent(22026, 22027));
    CHECK(kSeedAliasOfZero == 22026);

    // Legacy: a recording with NO SETUP_RACE event (every recording before 1.7) replays exactly as it was recorded.
    const std::vector<uint32_t> none;
    SetupRaceInput g = base;
    g.mode = OracleMode::Replay;
    g.recordedIterations = &none;
    d = DecideSetupRace(g);
    CHECK(d.legacy && !d.writeSeed && !d.appendEvent && !d.fatal);
    g.ordinal = 7; // no ordinal check either: there is nothing to match
    g.iteration = 999;
    d = DecideSetupRace(g);
    CHECK(d.legacy && !d.writeSeed && !d.fatal);
    g.pastEndOfRecording = true;
    d = DecideSetupRace(g);
    CHECK(d.legacy && !d.writeSeed && !d.fatal);
    g.recordedIterations = nullptr; // a null list is an empty one
    d = DecideSetupRace(g);
    CHECK(d.legacy && !d.writeSeed && !d.fatal);
    // …and an override on it has no recorded write to contradict: refused, never a silent no-op.
    g.seedOverride = 0x4321;
    d = DecideSetupRace(g);
    CHECK(d.fatal && !d.writeSeed && Contains(d.reason, "legacy"));
}

static void test_setup_race_events() {
    using namespace oracle;
    Recording r;
    r.events = { EventRecord{ kRecSetupRace, 412 }, EventRecord{ kRecSetupRace, 9120 } };
    CHECK(SetupRaceIterations(r) == (std::vector<uint32_t>{ 412, 9120 }));
    CHECK(FormatSetupRaceInfo(r) == "replaySeedWrite=header\nsetup_race #0 iter=412\nsetup_race #1 iter=9120\n");
    const Recording legacy;
    CHECK(SetupRaceIterations(legacy).empty());
    CHECK(FormatSetupRaceInfo(legacy) == "replaySeedWrite=legacy\n");
    // Through a real file: WriteSample writes one event at iteration records / 2, and read() keeps it.
    const auto path = TempPath("setup-race-info.mk64rec");
    CHECK(WriteSample(path, 10, true, true));
    Recording f;
    std::string err;
    CHECK(read(path.string(), f, err));
    CHECK(f.pads.size() == 10); // positive control: the file was read
    CHECK(SetupRaceIterations(f) == (std::vector<uint32_t>{ 5 }));
    CHECK(FormatSetupRaceInfo(f) == "replaySeedWrite=header\nsetup_race #0 iter=5\n");
}

static void test_cli_seed_flags() {
    OracleConfig cfg;
    // --oracle-seed-override N: replay only, 0..0xFFFF, the whole token (1.3's parser rule, as --oracle-seed).
    CHECK(Parse({ "--oracle-replay", "r" }, cfg) == -1 && cfg.seedOverride == -1); // default: none
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-seed-override", "0x4321" }, cfg) == -1 && cfg.seedOverride == 0x4321);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-seed-override", "17185" }, cfg) == -1 && cfg.seedOverride == 17185);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-seed-override", "0" }, cfg) == -1 && cfg.seedOverride == 0);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-seed-override", "65535" }, cfg) == -1 && cfg.seedOverride == 0xFFFF);
    for (const char* bad : { "70000", "65536", "-1", "+1", "0x43zz", "", "abc", "1.5" }) {
        CHECK(Parse({ "--oracle-replay", "r", "--oracle-seed-override", bad }, cfg) == 2);
    }
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-seed-override" }, cfg) == 2);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-seed-override", "1" }, cfg) == 2);
    CHECK(Parse({ "--oracle-seed-override", "1" }, cfg) == 2);
    // --oracle-seed is record-only: a replay writes the HEADER's seed (the control is --oracle-seed-override).
    CHECK(Parse({ "--oracle-record", "x" }, cfg) == -1 && cfg.seed == 0x1234 && !cfg.seedSetOnCli);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-seed", "5" }, cfg) == -1 && cfg.seed == 5 && cfg.seedSetOnCli);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-seed", "5" }, cfg) == 2);
    CHECK(Parse({ "--oracle-seed", "5" }, cfg) == 2); // with the oracle off it would silently do nothing
    // --oracle-no-seed-write: record only, and it contradicts an explicit seed.
    CHECK(Parse({ "--oracle-record", "x" }, cfg) == -1 && !cfg.noSeedWrite);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-no-seed-write" }, cfg) == -1 && cfg.noSeedWrite);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-no-seed-write" }, cfg) == 2);
    CHECK(Parse({ "--oracle-no-seed-write" }, cfg) == 2);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-no-seed-write", "--oracle-seed", "5" }, cfg) == 2);
    // Never beside a no-window mode (1.3 review fix 6): refused, not silently ignored.
    const auto rec = TempPath("cli-seed-info.mk64rec");
    CHECK(WriteSample(rec, 2, false, true));
    CHECK(Parse({ "--oracle-info", rec.string() }, cfg) == 0); // control: the info itself is fine
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-seed-override", "1" }, cfg) == 2);
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-seed", "1" }, cfg) == 2);
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-no-seed-write" }, cfg) == 2);
    const std::string fx = ORACLE_FIXTURES_DIR;
    const std::string a = fx + "/verify-identical-a.mk64hash";
    const std::string b = fx + "/verify-identical-b.mk64hash";
    CHECK(Parse({ "--oracle-verify", a, b }, cfg) == 0); // control: the pair alone verifies
    CHECK(Parse({ "--oracle-verify", a, b, "--oracle-seed-override", "1" }, cfg) == 2);
    CHECK(Parse({ "--oracle-verify", a, b, "--oracle-seed", "1" }, cfg) == 2);
    CHECK(Parse({ "--oracle-no-seed-write", "--oracle-verify", a, b }, cfg) == 2);
}

namespace {

// An independent transcription of random_u16 (src/racing/math_util.c:1010-1036) — the test's own, never the code under
// test. The state after one call IS the output, so two seeds with one first output give one stream forever.
uint16_t RandomU16Step(uint16_t seed) {
    uint16_t s = seed == 22026 ? 0 : seed;
    uint16_t t1 = (uint16_t) ((s & 0x00FF) << 8);
    t1 = (uint16_t) (t1 ^ s);
    s = (uint16_t) (((t1 & 0x00FF) << 8) + ((t1 & 0xFF00) >> 8));
    t1 = (uint16_t) (((t1 & 0x00FF) << 1) ^ s);
    const uint16_t t2 = (uint16_t) ((t1 >> 1) ^ 0xFF80);
    if ((t1 & 1) == 0) {
        s = t2 == 43605 ? 0 : (uint16_t) (t2 ^ 0x1FF4);
    } else {
        s = (uint16_t) (t2 ^ 0x8180);
    }
    return s;
}

} // namespace

static void test_seed_alias_classes() {
    // Group all 65536 seeds by first output: every class of two or more must be StreamEquivalent pairwise.
    std::map<uint16_t, std::vector<uint16_t>> byOutput;
    for (uint32_t s = 0; s <= 0xFFFF; s++) {
        byOutput[RandomU16Step((uint16_t) s)].push_back((uint16_t) s);
    }
    size_t classes = 0;
    for (const auto& kv : byOutput) {
        if (kv.second.size() < 2) {
            continue;
        }
        classes++;
        for (uint16_t x : kv.second) {
            for (uint16_t y : kv.second) {
                if (!oracle::StreamEquivalent(x, y)) {
                    std::fprintf(stderr, "  seeds 0x%04x and 0x%04x share first output 0x%04x\n", x, y, kv.first);
                }
                CHECK(oracle::StreamEquivalent(x, y));
            }
        }
    }
    CHECK(classes == 2); // measured 2026-10-29: {0x0000, 0x560a} -> 0xe074 and {0x06fd, 0x54aa} -> 0x0000
    CHECK(byOutput.size() == 65534);
    CHECK(RandomU16Step(0) == 0xe074 && RandomU16Step(0x06FD) == 0 && RandomU16Step(0x54AA) == 0); // the transcription
    // …and no seed is equivalent to a seed with a different first output (every seed against its neighbours, both
    // directions, plus a deterministic spread of far pairs).
    uint32_t wrong = 0;
    for (uint32_t s = 0; s <= 0xFFFF; s++) {
        for (uint32_t d : { 1u, 2u, 0x100u, 0x1234u, 0x8000u }) {
            const uint16_t a = (uint16_t) s, b = (uint16_t) (s + d);
            if (RandomU16Step(a) != RandomU16Step(b) && oracle::StreamEquivalent(a, b)) {
                wrong++;
            }
        }
        const uint16_t far = (uint16_t) (s * 40503u + 12345u);
        if (RandomU16Step((uint16_t) s) != RandomU16Step(far) && oracle::StreamEquivalent((uint16_t) s, far)) {
            wrong++;
        }
    }
    CHECK(wrong == 0);
    // The decision refuses the second pair too (header 0x54aa, override 0x06fd, and the reverse).
    const std::vector<uint32_t> one{ 100 };
    oracle::SetupRaceInput in;
    in.mode = OracleMode::Replay;
    in.iteration = 100;
    in.recordedIterations = &one;
    in.headerSeed = 0x54AA;
    in.seedOverride = 0x06FD;
    CHECK(oracle::DecideSetupRace(in).fatal);
    in.headerSeed = 0x06FD;
    in.seedOverride = 0x54AA;
    CHECK(oracle::DecideSetupRace(in).fatal);
    in.seedOverride = 0x06FE; // control: a neighbour is a real control
    CHECK(!oracle::DecideSetupRace(in).fatal);
}

// The hook runs BEFORE read_controllers(), and the replay learns it is past its last PADS record only inside that read
// (OnEndOfRecording sets sLive). So at the hook of iteration N = pads.size() "past the end" must already hold, or a race
// starting on that iteration aborts a valid replay.
static void test_replay_past_end() {
    using oracle::ReplayIterationPastEnd;
    CHECK(!ReplayIterationPastEnd(0, 10, false));
    CHECK(!ReplayIterationPastEnd(9, 10, false));
    CHECK(ReplayIterationPastEnd(10, 10, false)); // the first iteration with no recorded PADS: the case the review found
    CHECK(ReplayIterationPastEnd(11, 10, false));
    CHECK(ReplayIterationPastEnd(3, 10, true)); // live pads (sLive) is past the end whatever the index
    CHECK(ReplayIterationPastEnd(0, 0, false)); // a 0-PADS recording: every iteration
    // With it, a race at iteration N beyond the recorded events writes the header seed instead of aborting.
    const std::vector<uint32_t> ev{ 40 };
    oracle::SetupRaceInput in;
    in.mode = OracleMode::Replay;
    in.headerSeed = 0x1234;
    in.recordedIterations = &ev;
    in.ordinal = 1;
    in.iteration = 120;
    in.pastEndOfRecording = ReplayIterationPastEnd(in.iteration, 120, false);
    const oracle::SetupRaceDecision d = oracle::DecideSetupRace(in);
    CHECK(!d.fatal && d.writeSeed && d.seed == 0x1234);
    in.pastEndOfRecording = ReplayIterationPastEnd(119, 120, false); // control: inside the recording it is still refused
    in.iteration = 119;
    CHECK(oracle::DecideSetupRace(in).fatal);
}

// Checked when the recording loads (exit 2, before iteration 0 is hashed): an override that cannot contradict anything is a
// usage error whether or not the replay ever reaches a race. "" = accepted.
static void test_seed_override_problem() {
    using oracle::SeedOverrideProblem;
    CHECK(SeedOverrideProblem(0, 0x1234, -1).empty());  // no override: never a problem, legacy or not
    CHECK(SeedOverrideProblem(4, 0x1234, -1).empty());
    CHECK(SeedOverrideProblem(4, 0x1234, 0x4321).empty()); // a real control
    CHECK(SeedOverrideProblem(4, 0x1234, 0).empty());
    CHECK(Contains(SeedOverrideProblem(0, 0x1234, 0x4321), "legacy")); // nothing was written at record time
    CHECK(Contains(SeedOverrideProblem(4, 0x1234, 0x1234), "stream-equivalent"));
    CHECK(Contains(SeedOverrideProblem(4, 0, 22026), "stream-equivalent"));
    CHECK(Contains(SeedOverrideProblem(1, 0x54AA, 0x06FD), "stream-equivalent"));
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.6b.4 — the order of the main thread's audio interface and the audio frame (FINDING 1.5-F1).

static void test_audio_schedule() {
    using oracle::AudioFramePlan;
    using oracle::AudioSchedule;
    using oracle::AudioScheduleFor;
    using oracle::PlanAudioFrame;
    // D1 "always": with no flag at all (every mode, the oracle off too) the order is the fix.
    CHECK(AudioScheduleFor(false, false) == AudioSchedule::AfterInterface);
    CHECK(AudioScheduleFor(true, false) == AudioSchedule::Serial);
    CHECK(AudioScheduleFor(false, true) == AudioSchedule::Concurrent);
    // The fix: nothing starts before the iteration, one whole frame runs right after the interface, nothing is left to
    // wait for after the iteration.
    const AudioFramePlan fix = PlanAudioFrame(AudioSchedule::AfterInterface);
    CHECK(!fix.startBeforeIteration && !fix.endBeforeIteration && fix.wholeFrameAfterInterface && !fix.endAfterIteration);
    const AudioFramePlan serial = PlanAudioFrame(AudioSchedule::Serial);
    CHECK(serial.startBeforeIteration && serial.endBeforeIteration && !serial.wholeFrameAfterInterface &&
          !serial.endAfterIteration);
    const AudioFramePlan conc = PlanAudioFrame(AudioSchedule::Concurrent);
    CHECK(conc.startBeforeIteration && !conc.endBeforeIteration && !conc.wholeFrameAfterInterface && conc.endAfterIteration);
    // Every schedule starts exactly one frame and waits for it exactly once: a plan that starts two, or never waits, would
    // change how many audio frames a game iteration produces.
    for (const AudioSchedule s : { AudioSchedule::AfterInterface, AudioSchedule::Serial, AudioSchedule::Concurrent }) {
        const AudioFramePlan p = PlanAudioFrame(s);
        const int starts = (p.startBeforeIteration ? 1 : 0) + (p.wholeFrameAfterInterface ? 1 : 0);
        const int waits =
            (p.endBeforeIteration ? 1 : 0) + (p.wholeFrameAfterInterface ? 1 : 0) + (p.endAfterIteration ? 1 : 0);
        CHECK(starts == 1);
        CHECK(waits == 1);
        CHECK(!(p.endBeforeIteration && !p.startBeforeIteration)); // never wait for a frame that was not started
    }
    // Only the control overlaps. The fix and the serial probe never run the audio thread next to the iteration.
    CHECK(!oracle::AudioFrameOverlapsIteration(fix));
    CHECK(!oracle::AudioFrameOverlapsIteration(serial));
    CHECK(oracle::AudioFrameOverlapsIteration(conc));
    // The names the log prints. "serial" and "concurrent" are the two words FASE 1.4.5's summary line already used.
    CHECK(std::string(oracle::AudioScheduleName(AudioSchedule::AfterInterface)) == "after-interface");
    CHECK(std::string(oracle::AudioScheduleName(AudioSchedule::Serial)) == "serial");
    CHECK(std::string(oracle::AudioScheduleName(AudioSchedule::Concurrent)) == "concurrent");
}

static void test_cli_audio_schedule() {
    OracleConfig cfg;
    // No flag: the fix. The config carries no way to pick it, because it is not a choice.
    CHECK(Parse({ "--oracle-record", "x" }, cfg) == -1 && !cfg.probeAudioSerial && !cfg.probeAudioConcurrent);
    CHECK(oracle::AudioScheduleFor(cfg.probeAudioSerial, cfg.probeAudioConcurrent) == oracle::AudioSchedule::AfterInterface);
    CHECK(Parse({}, cfg) == -1 && cfg.mode == OracleMode::Off);
    CHECK(oracle::AudioScheduleFor(cfg.probeAudioSerial, cfg.probeAudioConcurrent) == oracle::AudioSchedule::AfterInterface);
    // The control, in a recording and in a replay.
    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-audio-concurrent" }, cfg) == -1 && cfg.probeAudioConcurrent &&
          !cfg.probeAudioSerial);
    CHECK(oracle::AudioScheduleFor(cfg.probeAudioSerial, cfg.probeAudioConcurrent) == oracle::AudioSchedule::Concurrent);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-probe-audio-concurrent", "--oracle-probe-straddle" }, cfg) == -1 &&
          cfg.probeAudioConcurrent && cfg.probeStraddle);
    // Two orders at once is a contradiction, in either order on the command line.
    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-audio-concurrent", "--oracle-probe-audio-serial" }, cfg) == 2);
    CHECK(Parse({ "--oracle-record", "x", "--oracle-probe-audio-serial", "--oracle-probe-audio-concurrent" }, cfg) == 2);
    // With the oracle off the old order is not reachable: a plain game always runs the fix.
    CHECK(Parse({ "--oracle-probe-audio-concurrent" }, cfg) == 2);
    // Next to a no-window mode it is refused like every probe.
    const auto rec = TempPath("cli-audio-info.mk64rec");
    CHECK(WriteSample(rec, 2, false, true));
    CHECK(Parse({ "--oracle-info", rec.string() }, cfg) == 0); // control
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-probe-audio-concurrent" }, cfg) == 2);
    CHECK(Parse({ "--oracle-verify", "a", "b", "--oracle-probe-audio-concurrent" }, cfg) == 2);
    // It takes no value.
    CHECK(Parse({ "--oracle-probe-audio-concurrent", "--oracle-record", "x" }, cfg) == -1 && cfg.probeAudioConcurrent &&
          cfg.mode == OracleMode::Record);
}

namespace {

// Source text with comments and all white space removed. Enough for the three functions below: none holds a string or a
// character literal with a slash or a quote in it.
std::string AudioGlueSqueeze(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size();) {
        if (text.compare(i, 2, "//") == 0) {
            while (i < text.size() && text[i] != '\n') {
                i++;
            }
        } else if (text.compare(i, 2, "/*") == 0) {
            const size_t e = text.find("*/", i + 2);
            i = e == std::string::npos ? text.size() : e + 2;
        } else {
            if (!std::isspace((unsigned char) text[i])) {
                out += text[i];
            }
            i++;
        }
    }
    return out;
}

// The squeezed body of the function whose squeezed signature (up to and including its '{') is `sig`. "" when the
// signature is absent or its braces do not balance.
std::string AudioGlueBody(const std::string& squeezed, const std::string& sig) {
    const size_t at = squeezed.find(sig);
    if (at == std::string::npos) {
        return "";
    }
    int depth = 1;
    const size_t start = at + sig.size();
    for (size_t i = start; i < squeezed.size(); i++) {
        if (squeezed[i] == '{') {
            depth++;
        } else if (squeezed[i] == '}' && --depth == 0) {
            return squeezed.substr(start, i - start);
        }
    }
    return "";
}

size_t AudioGlueCount(const std::string& hay, const std::string& needle) {
    size_t n = 0;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + needle.size())) {
        n++;
    }
    return n;
}

// What is wrong with the glue, given the text of src/main.c and src/port/Game.cpp. Empty = both functions follow the
// plan of OracleAudioOrder.h and hold no audio-frame call of their own.
std::vector<std::string> AudioGlueProblems(const std::string& mainC, const std::string& gameCpp) {
    std::vector<std::string> bad;
    const std::string m = AudioGlueSqueeze(mainC);
    const std::string g = AudioGlueSqueeze(gameCpp);
    // 1. thread5_iteration: the interface, then the hook, before anything else of the iteration.
    const std::string it = AudioGlueBody(m, "voidthread5_iteration(void){");
    if (it.empty()) {
        bad.push_back("main.c: thread5_iteration not found");
    } else if (it.rfind("func_800CB2C4();CM_AudioFrameAfterInterface();calculate_delta_time();", 0) != 0) {
        bad.push_back("main.c: thread5_iteration does not start with func_800CB2C4(); CM_AudioFrameAfterInterface();");
    }
    if (AudioGlueCount(m, "CM_AudioFrameAfterInterface(") != 1) {
        bad.push_back("main.c: CM_AudioFrameAfterInterface is not called exactly once");
    }
    // 2. The plan in force comes from the two probe flags and from nothing else.
    const std::string now = AudioGlueBody(g, "staticoracle::AudioFramePlanAudioPlanNow(){");
    if (now != "constOracleConfig&cfg=Oracle_Config();returnoracle::PlanAudioFrame(oracle::AudioScheduleFor("
               "cfg.probeAudioSerial,cfg.probeAudioConcurrent));") {
        bad.push_back("Game.cpp: AudioPlanNow is not PlanAudioFrame(AudioScheduleFor(serial, concurrent))");
    }
    // 3. The hook: one whole frame, only if the plan says so.
    const std::string hook = AudioGlueBody(g, "voidCM_AudioFrameAfterInterface(void){");
    if (hook != "if(AudioPlanNow().wholeFrameAfterInterface){GameEngine::StartAudioFrame();GameEngine::EndAudioFrame();}") {
        bad.push_back("Game.cpp: CM_AudioFrameAfterInterface is not `if (plan.wholeFrameAfterInterface) { start; end; }`");
    }
    // 4. push_frame: each of its three audio calls sits behind its own plan member, around thread5_iteration().
    const std::string pf = AudioGlueBody(g, "voidpush_frame(){");
    const std::string before = "constoracle::AudioFramePlanplan=AudioPlanNow();"
                               "if(plan.startBeforeIteration){GameEngine::StartAudioFrame();}"
                               "if(plan.endBeforeIteration){GameEngine::EndAudioFrame();}"
                               "GameEngine::Instance->StartFrame();thread5_iteration();"
                               "if(plan.endAfterIteration){GameEngine::EndAudioFrame();}";
    if (pf.empty()) {
        bad.push_back("Game.cpp: push_frame not found");
    } else if (pf.find(before) == std::string::npos) {
        bad.push_back("Game.cpp: push_frame does not follow the plan around thread5_iteration()");
    }
    if (AudioGlueCount(pf, "StartAudioFrame(") != 1 || AudioGlueCount(pf, "EndAudioFrame(") != 2) {
        bad.push_back("Game.cpp: push_frame holds an audio-frame call outside the plan");
    }
    // 5. No other audio-frame call in the file: 2 starts (push_frame, the hook), 3 waits.
    if (AudioGlueCount(g, "StartAudioFrame(") != 2 || AudioGlueCount(g, "EndAudioFrame(") != 3) {
        bad.push_back("Game.cpp: an audio-frame call outside push_frame and the hook");
    }
    return bad;
}

const char* const kAudioGlueMainC = R"(void other(void) { func_800CB2C4(); }
void thread5_iteration(void) {
    func_800CB2C4();
    CM_AudioFrameAfterInterface(); // the audio frame of this iteration
    calculate_delta_time();
    if (x) { return; }
}
)";

const char* const kAudioGlueGameCpp = R"(static oracle::AudioFramePlan AudioPlanNow() {
    const OracleConfig& cfg = Oracle_Config();
    return oracle::PlanAudioFrame(oracle::AudioScheduleFor(cfg.probeAudioSerial, cfg.probeAudioConcurrent));
}
void CM_AudioFrameAfterInterface(void) {
    if (AudioPlanNow().wholeFrameAfterInterface) {
        GameEngine::StartAudioFrame();
        GameEngine::EndAudioFrame();
    }
}
void push_frame() {
    ApplyPendingReset();
    const oracle::AudioFramePlan plan = AudioPlanNow();
    if (plan.startBeforeIteration) {
        GameEngine::StartAudioFrame();
    }
    if (plan.endBeforeIteration) {
        GameEngine::EndAudioFrame();
    }
    GameEngine::Instance->StartFrame();
    thread5_iteration();
    if (plan.endAfterIteration) {
        GameEngine::EndAudioFrame(); /* the control only */
    }
    Oracle_ProbeAfterAudio();
}
)";

std::string AudioGlueReplace(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    if (at != std::string::npos) {
        text.replace(at, from.size(), to);
    }
    return text;
}

} // namespace

// The checker on fixture text: it accepts the intended glue and names each way of leaving it. Without this, an empty
// problem list from the real files would prove nothing.
static void test_audio_glue_critic() {
    const std::string mc = kAudioGlueMainC;
    const std::string gc = kAudioGlueGameCpp;
    CHECK(AudioGlueProblems(mc, gc).empty());
    CHECK(AudioGlueSqueeze("a /* b */ c // d\n e") == "ace");
    CHECK(AudioGlueBody("voidf(){a{b}c}voidg(){d}", "voidg(){") == "d");
    CHECK(AudioGlueBody("voidf(){a{b}c}", "voidf(){") == "a{b}c");
    CHECK(AudioGlueBody("voidf(){a{b", "voidf(){").empty());
    // The fix undone at the glue: the hook call is gone.
    CHECK(!AudioGlueProblems(AudioGlueReplace(mc, "    CM_AudioFrameAfterInterface(); // the audio frame of this iteration\n", ""), gc)
               .empty());
    // The hook in the wrong place: after the first statement that follows the interface.
    CHECK(!AudioGlueProblems(AudioGlueReplace(AudioGlueReplace(mc, "    CM_AudioFrameAfterInterface(); // the audio frame of this iteration\n", ""),
                                              "calculate_delta_time();", "calculate_delta_time(); CM_AudioFrameAfterInterface();"),
                             gc)
               .empty());
    // The hook before the interface: the commands of iteration K would run one frame late.
    CHECK(!AudioGlueProblems(AudioGlueReplace(AudioGlueReplace(mc, "    CM_AudioFrameAfterInterface(); // the audio frame of this iteration\n", ""),
                                              "void thread5_iteration(void) {", "void thread5_iteration(void) { CM_AudioFrameAfterInterface();"),
                             gc)
               .empty());
    // A second hook call elsewhere in main.c: two audio frames in one iteration.
    CHECK(!AudioGlueProblems(AudioGlueReplace(mc, "void other(void) {", "void other(void) { CM_AudioFrameAfterInterface();"), gc)
               .empty());
    // push_frame starts the frame whatever the plan says: the overlap is back.
    CHECK(!AudioGlueProblems(mc, AudioGlueReplace(gc, "    if (plan.startBeforeIteration) {\n        GameEngine::StartAudioFrame();\n    }\n",
                                                  "    GameEngine::StartAudioFrame();\n"))
               .empty());
    // The hook runs its frame whatever the plan says: two frames under the two probes.
    CHECK(!AudioGlueProblems(mc, AudioGlueReplace(gc, "if (AudioPlanNow().wholeFrameAfterInterface) {", "if (true) {")).empty());
    // The plan no longer comes from the flags.
    CHECK(!AudioGlueProblems(mc, AudioGlueReplace(gc, "oracle::AudioScheduleFor(cfg.probeAudioSerial, cfg.probeAudioConcurrent)",
                                                  "oracle::AudioSchedule::Concurrent"))
               .empty());
    // One more audio-frame call somewhere else in Game.cpp.
    CHECK(!AudioGlueProblems(mc, gc + "void later() { GameEngine::StartAudioFrame(); }\n").empty());
    CHECK(!AudioGlueProblems(mc, gc + "void later() { GameEngine::EndAudioFrame(); }\n").empty());
    // The wait after the iteration made unconditional: the fix would wait for a frame that is not running (harmless), but
    // push_frame would no longer be the plan.
    CHECK(!AudioGlueProblems(mc, AudioGlueReplace(gc, "if (plan.endAfterIteration) {", "if (true) {")).empty());
}

// The real files. The sweep is the outside check: no file of src/ but Game.cpp (and the engine that defines them) starts
// or waits for an audio frame, so nothing can bring the overlap back from another place.
static void test_audio_glue() {
    namespace fs = std::filesystem;
    const fs::path src(ORACLE_SOURCE_DIR);
    const std::string mainC = ReadFile(src / "main.c");
    const std::string gameCpp = ReadFile(src / "port" / "Game.cpp");
    CHECK(!mainC.empty() && !gameCpp.empty());
    const std::vector<std::string> bad = AudioGlueProblems(mainC, gameCpp);
    for (const std::string& b : bad) {
        std::fprintf(stderr, "  audio glue: %s\n", b.c_str());
    }
    CHECK(bad.empty());
    std::set<std::string> callers;
    size_t scanned = 0;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(src, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string ext = it->path().extension().string();
        if (!it->is_regular_file() || (ext != ".c" && ext != ".cpp" && ext != ".h" && ext != ".hpp" && ext != ".mm")) {
            continue;
        }
        scanned++;
        const std::string text = AudioGlueSqueeze(ReadFile(it->path()));
        if (text.find("StartAudioFrame(") != std::string::npos || text.find("EndAudioFrame(") != std::string::npos) {
            callers.insert(fs::relative(it->path(), src).generic_string());
        }
    }
    CHECK(!ec);
    CHECK(scanned > 500); // the sweep saw the tree
    for (const std::string& c : callers) {
        if (c != "port/Game.cpp" && c != "port/Engine.cpp" && c != "port/Engine.h") {
            std::fprintf(stderr, "  audio glue: %s starts or waits for an audio frame\n", c.c_str());
        }
    }
    CHECK(callers == (std::set<std::string>{ "port/Engine.cpp", "port/Engine.h", "port/Game.cpp" }));
}

// ---------------------------------------------------------------------------------------------------------------------
// FASE 1.6b L6 — --oracle-accept-compiler "<recorded compiler>": the one refusal field a replay can be told to accept, and
// only for the value the flag names (FINDING L6: a clang 21 binary refuses every recording a clang 17 binary made).

namespace {

const char* const kL6Recorded = "clang 17.0.0 (clang-1700.6.4.2)";
const char* const kL6Live = "clang 21.0.0 (clang-2100.4.1.1)";

oracle::Header L6Header(const char* compiler) {
    oracle::Header h = BaseHeader();
    std::snprintf(h.compiler, sizeof h.compiler, "%s", compiler);
    return h;
}

} // namespace

static void test_accept_compiler() {
    const oracle::Header rec = L6Header(kL6Recorded), live = L6Header(kL6Live);
    // No flag: the refusal of FASE 1.5 stands. The two-argument call is the no-flag call.
    {
        const oracle::Compat c = oracle::CheckCompatible(rec, live);
        CHECK(!c.ok && c.field == "compiler" && c.recorded == kL6Recorded && c.live == kL6Live);
        CHECK(!c.compilerAccepted && c.accepted.empty() && c.acceptProblem.empty());
        const oracle::Compat e = oracle::CheckCompatible(rec, live, "");
        CHECK(!e.ok && e.field == "compiler" && !e.compilerAccepted && e.accepted.empty() && e.acceptProblem.empty());
    }
    // The flag names the RECORDED compiler exactly: the replay continues, and the acceptance is stated in full.
    {
        const oracle::Compat c = oracle::CheckCompatible(rec, live, kL6Recorded);
        CHECK(c.ok && c.field.empty() && c.compilerAccepted && c.acceptProblem.empty());
        CHECK(c.accepted == std::string("compiler recorded=") + kL6Recorded + " live=" + kL6Live + " accepted-by-flag");
        CHECK(c.notes.empty()); // not an informational field: it never joins buildVersion / binaryHash
    }
    // Any other value is refused as if the flag were absent, and the result says the flag is wrong about the recording.
    for (const char* wrong : { kL6Live,                            // the tempting mistake: the live compiler
                               "clang 17.0.0",                     // a prefix of the recorded value
                               "clang 17.0.0 (clang-1700.6.4.2) ", // a trailing space
                               " clang 17.0.0 (clang-1700.6.4.2)", // a leading space
                               "Clang 17.0.0 (clang-1700.6.4.2)",  // another case
                               "clang 17.0.0 (clang-1700.6.4.2)x", // the recorded value as a prefix
                               "clang 18.0.0 (clang-1800.0.0.0)",  // another compiler
                               "*" }) {
        const oracle::Compat c = oracle::CheckCompatible(rec, live, wrong);
        if (c.ok || c.field != "compiler" || c.compilerAccepted || c.acceptProblem.empty()) {
            std::fprintf(stderr, "  accept-compiler \"%s\": ok=%d field=%s accepted=%d problem=\"%s\"\n", wrong, c.ok ? 1 : 0,
                         c.field.c_str(), c.compilerAccepted ? 1 : 0, c.acceptProblem.c_str());
        }
        CHECK(!c.ok && c.field == "compiler" && !c.compilerAccepted && c.accepted.empty());
        CHECK(Contains(c.acceptProblem, "--oracle-accept-compiler") && Contains(c.acceptProblem, kL6Recorded));
    }
    // The flag accepts the compiler and NOTHING else: every other refusal field still refuses, by name, in the same order.
    for (size_t k = 1; k < std::size(kRefusalCases); k++) { // row 0 is the compiler itself
        oracle::Header one = L6Header(kL6Recorded);
        kRefusalCases[k].mutate(one);
        const oracle::Compat c = oracle::CheckCompatible(one, live, kL6Recorded);
        if (c.ok || c.field != kRefusalCases[k].field) {
            std::fprintf(stderr, "  accept-compiler + %s: ok=%d field=%s\n", kRefusalCases[k].field, c.ok ? 1 : 0, c.field.c_str());
        }
        CHECK(!c.ok && c.field == kRefusalCases[k].field);
        CHECK(c.compilerAccepted && c.acceptProblem.empty()); // the compiler was accepted; the refusal is the other field's
        CHECK(oracle::CheckCompatible(one, live).field == "compiler"); // control: without the flag the compiler is named first
        oracle::Header rest = L6Header(kL6Recorded);
        for (size_t j = k; j < std::size(kRefusalCases); j++) {
            kRefusalCases[j].mutate(rest);
        }
        CHECK(oracle::CheckCompatible(rest, live, kL6Recorded).field == kRefusalCases[k].field);
    }
    // The informational notes and the unchecked-archive flag are what they were.
    {
        oracle::Header r = L6Header(kL6Recorded);
        r.binaryHash = 0x99;
        const oracle::Compat c = oracle::CheckCompatible(r, live, kL6Recorded);
        CHECK(c.ok && c.compilerAccepted && c.notes.size() == 1 && Contains(c.notes[0], "binaryHash"));
        oracle::Header r0 = L6Header(kL6Recorded), l0 = L6Header(kL6Live);
        r0.gameArchiveHash = l0.gameArchiveHash = 0;
        const oracle::Compat z = oracle::CheckCompatible(r0, l0, kL6Recorded);
        CHECK(z.ok && z.compilerAccepted && z.archivesUnchecked);
    }
    // The recording's compiler IS the live compiler: nothing to accept. A flag that names it is true and changes nothing.
    // A flag that names another compiler is wrong about the recording: reported, so the caller refuses it (exit 2).
    {
        const oracle::Compat same = oracle::CheckCompatible(live, live, kL6Live);
        CHECK(same.ok && !same.compilerAccepted && same.accepted.empty() && same.acceptProblem.empty());
        const oracle::Compat wrong = oracle::CheckCompatible(live, live, kL6Recorded);
        CHECK(wrong.ok && !wrong.compilerAccepted && wrong.accepted.empty());
        CHECK(Contains(wrong.acceptProblem, "--oracle-accept-compiler") && Contains(wrong.acceptProblem, kL6Live));
    }
    // A field filled to its full 48 bytes has no NUL: the flag is compared with all 48 characters, no more and no fewer.
    {
        oracle::Header r = L6Header(kL6Recorded);
        std::memset(r.compiler, 'x', sizeof r.compiler);
        const std::string full(sizeof r.compiler, 'x');
        const oracle::Compat c = oracle::CheckCompatible(r, live, full);
        CHECK(c.ok && c.compilerAccepted);
        CHECK(!oracle::CheckCompatible(r, live, full.substr(1)).ok);
        CHECK(!oracle::CheckCompatible(r, live, full + "x").ok);
    }
}

static void test_cli_accept_compiler() {
    OracleConfig cfg;
    CHECK(Parse({ "--oracle-replay", "r" }, cfg) == -1 && cfg.acceptCompiler.empty()); // default: no flag
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-accept-compiler", kL6Recorded }, cfg) == -1 &&
          cfg.acceptCompiler == kL6Recorded);
    CHECK(Parse({ "--oracle-accept-compiler", kL6Recorded, "--oracle-replay", "r", "--oracle-exit-at-end" }, cfg) == -1 &&
          cfg.acceptCompiler == kL6Recorded && cfg.mode == OracleMode::Replay && cfg.exitAtEnd);
    // The value is taken as it is: no trimming, no case folding (the comparison with the header is exact).
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-accept-compiler", " X " }, cfg) == -1 && cfg.acceptCompiler == " X ");
    // It needs a value; the value is never empty, never another flag, never longer than the header field (48 bytes).
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-accept-compiler" }, cfg) == 2);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-accept-compiler", "" }, cfg) == 2);
    CHECK(Parse({ "--oracle-accept-compiler", "--oracle-replay", "r" }, cfg) == 2);
    const size_t fieldBytes = sizeof(oracle::Header::compiler);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-accept-compiler", std::string(fieldBytes, 'x') }, cfg) == -1 &&
          cfg.acceptCompiler.size() == fieldBytes);
    CHECK(Parse({ "--oracle-replay", "r", "--oracle-accept-compiler", std::string(fieldBytes + 1, 'x') }, cfg) == 2);
    // Replay only: in a recording, or with the oracle off, it would silently do nothing.
    CHECK(Parse({ "--oracle-record", "x" }, cfg) == -1); // control
    CHECK(Parse({ "--oracle-record", "x", "--oracle-accept-compiler", kL6Recorded }, cfg) == 2);
    CHECK(Parse({}, cfg) == -1); // control
    CHECK(Parse({ "--oracle-accept-compiler", kL6Recorded }, cfg) == 2);
    // Never beside a no-window mode: refused, not silently ignored.
    const auto rec = TempPath("cli-accept-info.mk64rec");
    CHECK(WriteSample(rec, 2, false, true));
    CHECK(Parse({ "--oracle-info", rec.string() }, cfg) == 0); // control: the info itself is fine
    CHECK(Parse({ "--oracle-info", rec.string(), "--oracle-accept-compiler", kL6Recorded }, cfg) == 2);
    const std::string fx = ORACLE_FIXTURES_DIR;
    const std::string a = fx + "/verify-identical-a.mk64hash";
    const std::string b = fx + "/verify-identical-b.mk64hash";
    CHECK(Parse({ "--oracle-verify", a, b }, cfg) == 0); // control: the pair alone verifies
    CHECK(Parse({ "--oracle-verify", a, b, "--oracle-accept-compiler", kL6Recorded }, cfg) == 2);
}

namespace {

// What the load path (Oracle.cpp EnsureLoaded) must say, read as text: the parsed flag reaches CheckCompatible; a refusal
// comes first (exit 3) and carries the flag's problem; a flag that is wrong about a compatible recording is refused
// (exit 2); the acceptance is logged; all of it before the recording's header is used. One message per broken rule.
std::vector<std::string> AcceptGlueProblems(const std::string& oracleCpp) {
    std::vector<std::string> bad;
    const std::string body = AudioGlueBody(AudioGlueSqueeze(oracleCpp), "voidEnsureLoaded(){");
    if (body.empty()) {
        bad.push_back("EnsureLoaded() not found");
        return bad;
    }
    const std::string call = "constoracle::Compatc=oracle::CheckCompatible(sRecording.header,live,cfg.acceptCompiler);";
    const std::string wrongFlag = "if(!c.acceptProblem.empty()){ReplayExit(2,c.acceptProblem);}";
    const std::string said = "if(c.compilerAccepted){SPDLOG_WARN(\"oracle:META{}\",c.accepted);}";
    const std::string used = "sHeader=sRecording.header;";
    if (AudioGlueCount(body, "CheckCompatible(") != 1 || AudioGlueCount(body, call) != 1) {
        bad.push_back("EnsureLoaded must call CheckCompatible once, with cfg.acceptCompiler");
    }
    const std::string refusal = AudioGlueBody(body, "if(!c.ok){");
    if (refusal.empty() || AudioGlueCount(refusal, "ReplayExit(3,") != 1 || AudioGlueCount(refusal, "c.acceptProblem") == 0) {
        bad.push_back("the refusal (exit 3) must carry the flag's problem");
    }
    if (AudioGlueCount(body, wrongFlag) != 1) {
        bad.push_back("a flag that does not name the recording's compiler must be refused (exit 2)");
    }
    if (AudioGlueCount(body, said) != 1) {
        bad.push_back("the acceptance must be logged as META");
    }
    if (AudioGlueCount(body, used) != 1) {
        bad.push_back("EnsureLoaded must take the recording's header once");
    }
    const size_t pCall = body.find(call), pRefuse = body.find("if(!c.ok){"), pWrong = body.find(wrongFlag), pSaid = body.find(said),
                 pUsed = body.find(used);
    if (bad.empty() && !(pCall < pRefuse && pRefuse < pWrong && pWrong < pSaid && pSaid < pUsed)) {
        bad.push_back("order: check, refusal, wrong flag, acceptance line, then the header is used");
    }
    return bad;
}

// One replacement that must apply exactly once. When it does not, the text comes back unchanged: the critic then finds no
// problem and the negative case that used it FAILS, so an edit that missed never passes for the wrong reason.
std::string L6Replace(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    if (at == std::string::npos || text.find(from, at + from.size()) != std::string::npos) {
        std::fprintf(stderr, "  L6Replace: not there exactly once: %s\n", from.c_str());
        return text;
    }
    return text.replace(at, from.size(), to);
}

// The load path as it must read (a fixture: the critic's positive control and the base of its negative cases).
const char* const kAcceptGlueFixture = R"L6(
void EnsureLoaded() {
    const OracleConfig& cfg = Oracle_Config();
    const oracle::Header live = oracle::MakeHeader(ORACLE_TICK_LOGIC, cfg.seed, &probe);
    const oracle::Compat c = oracle::CheckCompatible(sRecording.header, live, cfg.acceptCompiler);
    if (!c.ok) {
        std::string hint = c.field == "portArchiveHash" ? " (re-record it)" : "";
        if (!c.acceptProblem.empty()) {
            hint += " (" + c.acceptProblem + ")";
        }
        ReplayExit(3, "recording incompatible: field " + c.field + hint);
    }
    if (!c.acceptProblem.empty()) {
        ReplayExit(2, c.acceptProblem);
    }
    if (c.compilerAccepted) {
        SPDLOG_WARN("oracle: META {}", c.accepted);
    }
    sHeader = sRecording.header; // the hash log's metadata
    sReplayLoaded = true;
}
)L6";

} // namespace

static void test_accept_glue_critic() {
    const std::string ok = kAcceptGlueFixture;
    CHECK(AcceptGlueProblems(ok).empty());
    CHECK(!AcceptGlueProblems("void Other() {}").empty());
    // The flag is parsed and never reaches the check: every old recording stays refused, and the flag reads as broken.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "CheckCompatible(sRecording.header, live, cfg.acceptCompiler)",
                                        "CheckCompatible(sRecording.header, live)"))
               .empty());
    // The check gets a constant instead of the flag.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "live, cfg.acceptCompiler)", "live, \"\")")).empty());
    CHECK(!AcceptGlueProblems(L6Replace(ok, "live, cfg.acceptCompiler)", "live, sRecording.header.compiler)")).empty());
    // A wrong flag on a compatible recording passes in silence.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "    if (!c.acceptProblem.empty()) {\n        ReplayExit(2, c.acceptProblem);\n    }\n", ""))
               .empty());
    // ...or it is only logged.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "        ReplayExit(2, c.acceptProblem);\n", "        SPDLOG_WARN(c.acceptProblem);\n"))
               .empty());
    // The acceptance leaves no line in the log.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "    if (c.compilerAccepted) {\n        SPDLOG_WARN(\"oracle: META {}\", c.accepted);\n    }\n", ""))
               .empty());
    // The refusal no longer says that the flag was wrong.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "        if (!c.acceptProblem.empty()) {\n            hint += \" (\" + c.acceptProblem + \")\";\n        }\n", ""))
               .empty());
    // The refusal no longer exits.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "        ReplayExit(3, \"recording incompatible: field \" + c.field + hint);\n", "")).empty());
    // The recording's header is taken before the check.
    CHECK(!AcceptGlueProblems(L6Replace(L6Replace(ok, "    sHeader = sRecording.header; // the hash log's metadata\n", ""),
                                        "    const oracle::Compat c =", "    sHeader = sRecording.header;\n    const oracle::Compat c ="))
               .empty());
    // A second check without the flag.
    CHECK(!AcceptGlueProblems(L6Replace(ok, "    sReplayLoaded = true;\n",
                                        "    (void) oracle::CheckCompatible(sRecording.header, live);\n    sReplayLoaded = true;\n"))
               .empty());
}

// The real file, and the outside check: no other file of src/ decides whether a recording is compatible.
static void test_accept_glue() {
    namespace fs = std::filesystem;
    const fs::path src(ORACLE_SOURCE_DIR);
    const std::string oracleCpp = ReadFile(src / "port" / "oracle" / "Oracle.cpp");
    CHECK(!oracleCpp.empty());
    const std::vector<std::string> bad = AcceptGlueProblems(oracleCpp);
    for (const std::string& b : bad) {
        std::fprintf(stderr, "  accept-compiler glue: %s\n", b.c_str());
    }
    CHECK(bad.empty());
    std::set<std::string> callers;
    size_t scanned = 0;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(src, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string ext = it->path().extension().string();
        if (!it->is_regular_file() || (ext != ".c" && ext != ".cpp" && ext != ".h" && ext != ".hpp" && ext != ".mm")) {
            continue;
        }
        scanned++;
        if (AudioGlueSqueeze(ReadFile(it->path())).find("CheckCompatible(") != std::string::npos) {
            callers.insert(fs::relative(it->path(), src).generic_string());
        }
    }
    CHECK(!ec);
    CHECK(scanned > 500); // the sweep saw the tree
    if (callers.size() != 3) {
        for (const std::string& c : callers) {
            std::fprintf(stderr, "  accept-compiler glue: CheckCompatible( in %s\n", c.c_str());
        }
    }
    CHECK(callers == (std::set<std::string>{ "port/oracle/Oracle.cpp", "port/oracle/OracleReplay.cpp", "port/oracle/OracleReplay.h" }));
}
