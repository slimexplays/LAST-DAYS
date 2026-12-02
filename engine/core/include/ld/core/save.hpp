#pragma once

#include "ld/core/time.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ld::core {

/// On-disk save container: magic + version + payload + CRC32.
///
/// Layout (all little-endian):
///   u32 magic 'LDYS' | u16 formatVersion | u16 schemaVersion
///   u32 payloadSize | payload bytes | u32 crc32(payload)
///
/// A save is rejected as corrupt if the magic, sizes or CRC do not match.
class SaveFile {
public:
    static constexpr std::uint32_t kMagic = 0x5359444Eu;  // 'N','D','Y','S' LE
    static constexpr std::uint16_t kFormatVersion = 1;

    struct Header {
        std::uint16_t schemaVersion = 0;
        std::vector<std::uint8_t> payload;
    };

    /// Encode; payload is opaque to this layer (see RunState below).
    [[nodiscard]] static std::vector<std::uint8_t> encode(std::uint16_t schemaVersion,
                                                          const std::vector<std::uint8_t>& payload);

    /// Decode and verify. Returns false on any integrity failure.
    [[nodiscard]] static bool decode(const std::vector<std::uint8_t>& data, Header& out);

    /// Read a file from disk. Returns false if missing or corrupt.
    [[nodiscard]] static bool readFile(const std::filesystem::path& path,
                                       Header& out,
                                       std::string* why = nullptr);

    /// Atomically write a file: temp file -> flush -> fsync -> rename.
    ///
    /// If anything fails part-way the original file is untouched. This is the
    /// property that makes "do not reset because the app crashed" achievable.
    [[nodiscard]] static bool writeFileAtomic(const std::filesystem::path& path,
                                              std::uint16_t schemaVersion,
                                              const std::vector<std::uint8_t>& payload,
                                              std::string* why = nullptr);
};

/// The saveframe-relevant part of a run, versioned.
///
/// Deliberately a plain aggregate: adding a field means writing a migration in
/// SaveManager, not silently breaking every existing save.
struct RunState {
    static constexpr std::uint16_t kSchemaVersion = 1;

    std::string runId;
    std::uint64_t worldSeed = 0;
    ClockSnapshot clock;

    // Placeholder world-state slot for later phases (inventory, structures...).
    // Kept as raw bytes so Phase 0 does not pretend to save what it cannot.
    std::vector<std::uint8_t> worldBlob;

    [[nodiscard]] std::vector<std::uint8_t> encode() const;
    [[nodiscard]] static bool decode(const std::vector<std::uint8_t>& payload, RunState& out);
};

/// How many rotating backup slots to keep behind the live save.
inline constexpr int kBackupSlots = 3;

/// Result of a save/load attempt, so callers (and tests) can see exactly what
/// happened instead of guessing from a bool.
enum class IoResult : std::uint8_t {
    Ok = 0,
    NotFound,
    Corrupt,
    WriteFailed,
    VersionTooNew,
};

[[nodiscard]] const char* ioResultName(IoResult r) noexcept;

/// Manages the live save plus rotating backups.
///
/// Directory layout:
///   <dir>/slot0.sav  live
///   <dir>/slot1.sav  backup 1 (most recent rotation)
///   <dir>/slot2.sav  backup 2
///
/// On each save the existing live file is rotated into slot1 before the new
/// live file is written atomically, so a crash mid-save can never lose every
/// copy of a run.
class SaveManager {
public:
    explicit SaveManager(std::filesystem::path directory);

    [[nodiscard]] IoResult save(const RunState& state);
    [[nodiscard]] IoResult load(RunState& out);          ///< live, else newest valid backup
    [[nodiscard]] IoResult loadSlot(int slot, RunState& out);

    [[nodiscard]] bool hasSave() const;
    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return dir_; }
    [[nodiscard]] int rotationCount() const noexcept { return rotations_; }

    /// Which slot load() actually used (-1 if none). Useful for UI/logging.
    [[nodiscard]] int lastLoadedSlot() const noexcept { return lastLoadedSlot_; }

private:
    [[nodiscard]] std::filesystem::path slotPath(int slot) const;
    [[nodiscard]] IoResult loadRawSlot(int slot, RunState& out);
    void rotate();

    std::filesystem::path dir_;
    int rotations_ = 0;
    int lastLoadedSlot_ = -1;
};

[[nodiscard]] std::string makeRunId(std::uint64_t seed, std::uint64_t nonce);

}  // namespace ld::core
