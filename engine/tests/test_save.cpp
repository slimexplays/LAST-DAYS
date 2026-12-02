// Unit tests for ld::core save system.
//
// Focus: the brief's hard requirements around never losing a run.
//   * atomic write (temp -> verify -> rename)
//   * CRC integrity detection and rejection of truncated/garbage files
//   * rotating backups recycle a run even if the live file is destroyed
//   * version fencing (refuse to load a save from a newer build)

#include "ld/core/bytes.hpp"
#include "ld/core/save.hpp"

#include "test_framework.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace ld::core;

fs::path freshDir(const char* name) {
    const fs::path p = fs::temp_directory_path() / "lastdays_tests" / name;
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p, ec);
    return p;
}

RunState makeState(std::uint64_t seed, std::uint64_t activeMs) {
    RunState s;
    s.runId = makeRunId(seed, 42u);
    s.worldSeed = seed;
    RunClock clock;
    clock.advanceActive(activeMs);
    s.clock = clock.snapshot();
    return s;
}

// ---------------------------------------------------------------- byte level

LD_TEST(testCrcKnownVectors) {
    // "123456789" is the canonical CRC-32/ISO-HDLC check value.
    const std::string s = "123456789";
    const std::uint32_t c = crc32(reinterpret_cast<const std::uint8_t*>(s.data()), s.size());
    CHECK(c == 0xCBF43926u);

    CHECK(crc32(std::vector<std::uint8_t>{}) == 0u);
    std::vector<std::uint8_t> one{0x00};
    CHECK(crc32(one) != 0u);  // sanity: not a degenerate function
}

LD_TEST(testByteRoundTrip) {
    ByteWriter w;
    w.u8(0xABu);
    w.u16(0xBEEFu);
    w.u32(0xDEADBEEFu);
    w.u64(0x0123456789ABCDEFull);
    w.f32(3.5f);
    w.str("hello");
    w.bytes({1u, 2u, 3u});

    const std::vector<std::uint8_t> data = w.buffer();
    ByteReader r(data.data(), data.size());

    std::uint8_t a = 0; std::uint16_t b = 0; std::uint32_t c = 0;
    std::uint64_t d = 0; float f = 0.0f; std::string s; std::vector<std::uint8_t> v;
    CHECK(r.u8(a)); CHECK(r.u16(b)); CHECK(r.u32(c)); CHECK(r.u64(d));
    CHECK(r.f32(f)); CHECK(r.str(s)); CHECK(r.bytes(v));
    CHECK(a == 0xABu);
    CHECK(b == 0xBEEFu);
    CHECK(c == 0xDEADBEEFu);
    CHECK(d == 0x0123456789ABCDEFull);
    CHECK(f == 3.5f);
    CHECK(s == "hello");
    CHECK((v == std::vector<std::uint8_t>{1u, 2u, 3u}));
    CHECK(r.atEnd());
}

LD_TEST(testReaderIsBoundsChecked) {
    const std::vector<std::uint8_t> tiny{1u, 2u, 3u};
    ByteReader r(tiny.data(), tiny.size());

    std::uint32_t v = 0;
    CHECK(!r.u32(v));        // only 3 bytes available
    CHECK(!r.ok());

    ByteReader r2(tiny.data(), tiny.size());
    std::uint8_t a = 0;
    CHECK(r2.u8(a));
    const std::vector<std::uint8_t> justOne{7u};
    ByteReader r3(justOne.data(), justOne.size());
    std::uint64_t big = 0;
    CHECK(!r3.u64(big));
}

// --------------------------------------------------------------- file format

LD_TEST(testSaveFileEnvelope) {
    const std::vector<std::uint8_t> payload{9u, 8u, 7u, 6u};
    const std::vector<std::uint8_t> bytes = SaveFile::encode(1u, payload);

    SaveFile::Header h;
    CHECK(SaveFile::decode(bytes, h));
    CHECK(h.schemaVersion == 1u);
    CHECK(h.payload == payload);

    // Flip one payload byte: CRC must catch it.
    std::vector<std::uint8_t> tampered = bytes;
    tampered[tampered.size() - 6] ^= 0xFFu;
    SaveFile::Header h2;
    CHECK(!SaveFile::decode(tampered, h2));

    // Truncation must be caught, not crash.
    std::vector<std::uint8_t> truncated(bytes.begin(), bytes.end() - 2);
    SaveFile::Header h3;
    CHECK(!SaveFile::decode(truncated, h3));

    // Trailing garbage must be rejected.
    std::vector<std::uint8_t> extra = bytes;
    extra.push_back(0x00u);
    SaveFile::Header h4;
    CHECK(!SaveFile::decode(extra, h4));

    // Empty and garbage buffers must be rejected.
    SaveFile::Header h5;
    CHECK(!SaveFile::decode({}, h5));
    CHECK(!SaveFile::decode(std::vector<std::uint8_t>(64, 0xFFu), h5));
}

LD_TEST(testRunStateRoundTrip) {
    RunState s = makeState(0xC0FFEEu, 7u * 60u * 1000u + 321u);
    s.worldBlob = {1u, 2u, 3u, 4u, 5u};

    RunState out;
    CHECK(RunState::decode(s.encode(), out));
    CHECK(out.runId == s.runId);
    CHECK(out.worldSeed == s.worldSeed);
    CHECK(out.clock == s.clock);
    CHECK(out.worldBlob == s.worldBlob);
}

LD_TEST(testRunStateRejectsOutOfRangeClock) {
    RunState s = makeState(1u, 1000u);
    s.clock.day = 99u;  // no such preparation day
    RunState out;
    CHECK(!RunState::decode(s.encode(), out));
}

// ------------------------------------------------------------ SaveManager IO

LD_TEST(testSaveLoadRoundTrip) {
    const fs::path dir = freshDir("roundtrip");
    SaveManager mgr(dir);

    CHECK(!mgr.hasSave());
    RunState out;
    CHECK(mgr.load(out) == IoResult::NotFound);

    const RunState s = makeState(12345u, 5u * 60u * 1000u);
    CHECK(mgr.save(s) == IoResult::Ok);
    CHECK(mgr.hasSave());

    RunState loaded;
    CHECK(mgr.load(loaded) == IoResult::Ok);
    CHECK(loaded.worldSeed == s.worldSeed);
    CHECK(loaded.clock == s.clock);
    CHECK(mgr.lastLoadedSlot() == 0);
}

LD_TEST(testNoTempFilesLeftBehind) {
    const fs::path dir = freshDir("notmp");
    SaveManager mgr(dir);
    for (int i = 0; i < 4; ++i) {
        CHECK(mgr.save(makeState(7u, static_cast<std::uint64_t>(i) * 1000u)) == IoResult::Ok);
    }
    int tmpCount = 0;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() == ".tmp") {
            ++tmpCount;
        }
    }
    CHECK(tmpCount == 0);
}

LD_TEST(testCorruptLiveFallsBackToBackup) {
    const fs::path dir = freshDir("fallback");
    SaveManager mgr(dir);

    // Three distinct saves -> live in slot0, older ones rotated to slot1/2.
    const RunState s1 = makeState(100u, 1u * 60u * 1000u);
    const RunState s2 = makeState(200u, 2u * 60u * 1000u);
    const RunState s3 = makeState(300u, 3u * 60u * 1000u);
    CHECK(mgr.save(s1) == IoResult::Ok);
    CHECK(mgr.save(s2) == IoResult::Ok);
    CHECK(mgr.save(s3) == IoResult::Ok);

    // Simulate a power loss mid-write / filesystem corruption.
    {
        std::ofstream bad(dir / "slot0.sav", std::ios::binary | std::ios::trunc);
        bad << "this is not a save file";
    }

    RunState recovered;
    CHECK(mgr.load(recovered) == IoResult::Ok);
    CHECK(mgr.lastLoadedSlot() == 1);          // came from backup
    CHECK(recovered.worldSeed == s2.worldSeed); // newest surviving state
    CHECK(recovered.clock == s2.clock);
}

LD_TEST(testAllSlotsCorruptIsReported) {
    const fs::path dir = freshDir("allcorrupt");
    SaveManager mgr(dir);
    CHECK(mgr.save(makeState(1u, 1000u)) == IoResult::Ok);

    for (int slot = 0; slot <= kBackupSlots; ++slot) {
        std::ofstream bad(dir / ("slot" + std::to_string(slot) + ".sav"),
                          std::ios::binary | std::ios::trunc);
        bad << "garbage";
    }
    RunState out;
    CHECK(mgr.load(out) == IoResult::Corrupt);
    CHECK(mgr.lastLoadedSlot() == -1);
}

LD_TEST(testVersionFence) {
    const fs::path dir = freshDir("versionfence");
    fs::create_directories(dir);
    const RunState s = makeState(5u, 500u);
    // Write with a future schema version.
    CHECK(SaveFile::writeFileAtomic(dir / "slot0.sav",
                                    static_cast<std::uint16_t>(RunState::kSchemaVersion + 1u),
                                    s.encode()));
    SaveManager mgr(dir);
    RunState out;
    CHECK(mgr.load(out) == IoResult::VersionTooNew);
}

LD_TEST(testRotationIsBounded) {
    const fs::path dir = freshDir("rotation");
    SaveManager mgr(dir);
    for (int i = 0; i < 10; ++i) {
        CHECK(mgr.save(makeState(static_cast<std::uint64_t>(i), 1000u)) == IoResult::Ok);
    }
    int saves = 0;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() == ".sav") {
            ++saves;
        }
    }
    CHECK(saves == kBackupSlots + 1);  // live + backups
    CHECK(mgr.rotationCount() == 10);

    // slot0 holds the newest.
    RunState live;
    CHECK(mgr.loadSlot(0, live) == IoResult::Ok);
    CHECK(live.worldSeed == 9u);
}

LD_TEST(testPausedClockSurvivesProcessDeath) {
    const fs::path dir = freshDir("resume");
    {
        SaveManager mgr(dir);
        RunClock clock;
        clock.advanceActive(12u * 60u * 1000u + 3456u);  // 12 min in
        RunState s;
        s.runId = makeRunId(777u, 1u);
        s.worldSeed = 777u;
        s.clock = clock.snapshot();
        CHECK(mgr.save(s) == IoResult::Ok);
    }
    // Process gone. Later, a fresh run loads from disk.
    {
        SaveManager mgr(dir);
        RunState loaded;
        CHECK(mgr.load(loaded) == IoResult::Ok);

        RunClock resumed;
        CHECK(resumed.restore(loaded.clock));
        CHECK(resumed.prepRemainingMs() == 100u * 60u * 1000u - (12u * 60u * 1000u + 3456u));

        // No wall-clock elapsed time may have been added.
        CHECK(resumed.totalActiveMs() == 12u * 60u * 1000u + 3456u);
    }
}
