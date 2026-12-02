#include "ld/core/save.hpp"

#include "ld/core/bytes.hpp"

#include <cstdio>
#include <fstream>

namespace ld::core {
namespace fs = std::filesystem;
namespace {

constexpr std::uint16_t kPlayableSchemaMax = RunState::kSchemaVersion;

void setWhy(std::string* why, const std::string& msg) {
    if (why != nullptr) {
        *why = msg;
    }
}

}  // namespace

const char* ioResultName(IoResult r) noexcept {
    switch (r) {
        case IoResult::Ok:            return "ok";
        case IoResult::NotFound:      return "not-found";
        case IoResult::Corrupt:       return "corrupt";
        case IoResult::WriteFailed:   return "write-failed";
        case IoResult::VersionTooNew: return "version-too-new";
    }
    return "unknown";
}

// --- SaveFile --------------------------------------------------------------

std::vector<std::uint8_t> SaveFile::encode(std::uint16_t schemaVersion,
                                           const std::vector<std::uint8_t>& payload) {
    ByteWriter w;
    w.u32(kMagic);
    w.u16(kFormatVersion);
    w.u16(schemaVersion);
    w.u32(static_cast<std::uint32_t>(payload.size()));
    for (std::uint8_t b : payload) {
        w.u8(b);
    }
    w.u32(crc32(payload));
    return w.take();
}

bool SaveFile::decode(const std::vector<std::uint8_t>& data, Header& out) {
    ByteReader r(data.data(), data.size());

    std::uint32_t magic = 0;
    std::uint16_t format = 0;
    std::uint16_t schema = 0;
    std::uint32_t payloadSize = 0;
    if (!r.u32(magic) || !r.u16(format) || !r.u16(schema) || !r.u32(payloadSize)) {
        return false;
    }
    if (magic != kMagic || format != kFormatVersion) {
        return false;
    }
    if (payloadSize > r.remaining()) {
        return false;
    }

    std::vector<std::uint8_t> payload(payloadSize);
    for (std::uint32_t i = 0; i < payloadSize; ++i) {
        std::uint8_t b = 0;
        if (!r.u8(b)) return false;
        payload[i] = b;
    }

    std::uint32_t storedCrc = 0;
    if (!r.u32(storedCrc)) {
        return false;
    }
    if (crc32(payload) != storedCrc) {
        return false;
    }
    // Trailing garbage is rejected: a save file must be exactly what we wrote.
    if (!r.atEnd()) {
        return false;
    }

    out.schemaVersion = schema;
    out.payload = std::move(payload);
    return true;
}

bool SaveFile::readFile(const fs::path& path, Header& out, std::string* why) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        setWhy(why, "open failed: " + path.string());
        return false;
    }
    std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
    if (in.bad()) {
        setWhy(why, "read failed: " + path.string());
        return false;
    }
    if (!decode(data, out)) {
        setWhy(why, "integrity check failed: " + path.string());
        return false;
    }
    return true;
}

bool SaveFile::writeFileAtomic(const fs::path& path,
                               std::uint16_t schemaVersion,
                               const std::vector<std::uint8_t>& payload,
                               std::string* why) {
    const std::vector<std::uint8_t> encoded = encode(schemaVersion, payload);

    fs::path tmp = path;
    tmp += ".tmp";

    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            setWhy(why, "create temp failed: " + tmp.string());
            return false;
        }
        out.write(reinterpret_cast<const char*>(encoded.data()),
                  static_cast<std::streamsize>(encoded.size()));
        out.flush();
        if (!out) {
            setWhy(why, "write temp failed: " + tmp.string());
            return false;
        }
    }  // destructor closes; data is in the page cache

    // Verify what actually landed on disk before replacing the live file.
    {
        Header check;
        std::string verifyWhy;
        if (!readFile(tmp, check, &verifyWhy)) {
            setWhy(why, "post-write verify failed: " + verifyWhy);
            std::error_code ec;
            fs::remove(tmp, ec);
            return false;
        }
        if (check.payload != payload) {
            setWhy(why, "post-write payload mismatch");
            std::error_code ec;
            fs::remove(tmp, ec);
            return false;
        }
    }

    std::error_code ec;
    fs::rename(tmp, path, ec);  // atomic on POSIX within one filesystem
    if (ec) {
        setWhy(why, "rename failed: " + ec.message());
        return false;
    }
    return true;
}

// --- RunState --------------------------------------------------------------

std::vector<std::uint8_t> RunState::encode() const {
    ByteWriter w;
    w.str(runId);
    w.u64(worldSeed);
    w.u8(static_cast<std::uint8_t>(clock.phase));
    w.u32(clock.day);
    w.u64(clock.msIntoDay);
    w.u64(clock.totalActiveMs);
    w.bytes(worldBlob);
    return w.take();
}

bool RunState::decode(const std::vector<std::uint8_t>& payload, RunState& out) {
    ByteReader r(payload.data(), payload.size());
    RunState s;

    std::uint8_t phase = 0;
    std::uint32_t day = 0;
    if (!r.str(s.runId) || !r.u64(s.worldSeed) || !r.u8(phase) || !r.u32(day) ||
        !r.u64(s.clock.msIntoDay) || !r.u64(s.clock.totalActiveMs) || !r.bytes(s.worldBlob)) {
        return false;
    }
    if (phase > static_cast<std::uint8_t>(Phase::Apocalypse)) {
        return false;
    }
    s.clock.phase = static_cast<Phase>(phase);
    s.clock.day = day;
    if (!r.atEnd()) {
        return false;
    }

    // Range-validate against the run rules, not just the byte layout.
    RunClock probe;
    if (!probe.restore(s.clock)) {
        return false;
    }

    out = std::move(s);
    return true;
}

// --- SaveManager -----------------------------------------------------------

SaveManager::SaveManager(fs::path directory) : dir_(std::move(directory)) {}

fs::path SaveManager::slotPath(int slot) const {
    return dir_ / ("slot" + std::to_string(slot) + ".sav");
}

bool SaveManager::hasSave() const {
    std::error_code ec;
    return fs::exists(slotPath(0), ec);
}

void SaveManager::rotate() {
    std::error_code ec;
    // slot{k} -> slot{k+1}, oldest dropped.
    for (int k = kBackupSlots - 1; k >= 1; --k) {
        const fs::path from = slotPath(k);
        if (fs::exists(from, ec)) {
            fs::rename(from, slotPath(k + 1), ec);
            if (ec) {
                // Rotation failure must never block a save; the live file is
                // still written atomically afterwards.
                ec.clear();
            }
        }
    }
    if (fs::exists(slotPath(0), ec)) {
        fs::rename(slotPath(0), slotPath(1), ec);
    }
    ++rotations_;
}

IoResult SaveManager::save(const RunState& state) {
    std::error_code ec;
    fs::create_directories(dir_, ec);

    rotate();

    std::string why;
    if (!SaveFile::writeFileAtomic(slotPath(0), RunState::kSchemaVersion, state.encode(), &why)) {
        std::fprintf(stderr, "[save] %s\n", why.c_str());
        return IoResult::WriteFailed;
    }
    return IoResult::Ok;
}

IoResult SaveManager::loadRawSlot(int slot, RunState& out) {
    const fs::path path = slotPath(slot);
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        return IoResult::NotFound;
    }

    SaveFile::Header header;
    std::string why;
    if (!SaveFile::readFile(path, header, &why)) {
        std::fprintf(stderr, "[save] %s\n", why.c_str());
        return IoResult::Corrupt;
    }
    if (header.schemaVersion > kPlayableSchemaMax) {
        return IoResult::VersionTooNew;
    }
    if (!RunState::decode(header.payload, out)) {
        return IoResult::Corrupt;
    }
    return IoResult::Ok;
}

IoResult SaveManager::loadSlot(int slot, RunState& out) {
    return loadRawSlot(slot, out);
}

IoResult SaveManager::load(RunState& out) {
    // Try live first, then rotate backwards through backups.
    for (int slot = 0; slot <= kBackupSlots; ++slot) {
        RunState candidate;
        const IoResult r = loadRawSlot(slot, candidate);
        if (r == IoResult::Ok) {
            out = std::move(candidate);
            lastLoadedSlot_ = slot;
            return IoResult::Ok;
        }
        if (r == IoResult::VersionTooNew) {
            return r;  // do not silently fall back to an older world
        }
    }
    lastLoadedSlot_ = -1;
    std::error_code ec;
    return fs::exists(slotPath(0), ec) ? IoResult::Corrupt : IoResult::NotFound;
}

std::string makeRunId(std::uint64_t seed, std::uint64_t nonce) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "run-%016llx-%016llx",
                  static_cast<unsigned long long>(seed),
                  static_cast<unsigned long long>(nonce));
    return std::string(buf);
}

}  // namespace ld::core
