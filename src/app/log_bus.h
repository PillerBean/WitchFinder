// LogBus: opt-in, thread-safe diagnostic log for WitchFinder's activity dock.
//
// Modelled on the SlimeFinder LogBus/LogPanel work:
//   * default Off: log() returns without allocating or touching the disk;
//   * Brief = INFO and above, Detailed = DEBUG and above;
//   * in-memory ring (last kMaxEntries entries, with a dropped counter) for the
//     activity-dock log tab;
//   * daily UTF-8 file <logs>/performance-YYYY-MM-DD.log, flushed per entry;
//   * keepDays cleanup of old performance-*.log files.
//
// This layer deliberately has no Qt dependency so it can be unit-tested with
// the console test executable.  The UI text is composed by QmlBridge.
#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace witchfinder {

enum class LogLevel : int {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3,
};

enum class LogMode : int {
    Off = 0,
    Brief = 1,     // INFO, WARNING, ERROR
    Detailed = 2,  // DEBUG and above
};

struct LogEntry {
    double t = 0.0;          // seconds since process start (monotonic)
    std::string time;        // local HH:MM:SS at entry time
    LogLevel level = LogLevel::Info;
    std::string text;        // UTF-8 message, without level/time prefix
};

class LogBus {
public:
    static constexpr std::size_t kMaxEntries = 10000;
    static constexpr int kDefaultKeepDays = 7;

    /// Configure the log directory and optional retention; creates the folder.
    /// Returns false when the directory cannot be created (lastError() explains).
    static bool init(const std::filesystem::path& logDir, int keepDays = kDefaultKeepDays);

    /// Switch mode.  Off flushes and closes the file.  Enabling opens today's
    /// file in append mode; returns false and falls back to Off on I/O error.
    static bool setMode(LogMode mode);
    static LogMode mode();
    static bool enabled();

    static void log(LogLevel level, const std::string& message);
    static void debug(const std::string& message);
    static void info(const std::string& message);
    static void warning(const std::string& message);
    static void error(const std::string& message);

    /// Copy of the current ring, oldest first.
    static std::vector<LogEntry> snapshot();
    /// Clear the in-memory ring and dropped counter; the log file is untouched.
    static void clear();
    static std::size_t droppedCount();
    /// Monotonic change counter (log/clear/mode/init) for throttled UI refresh.
    static std::uint64_t revision();

    static std::wstring currentFile();
    static std::wstring directory();
    static std::string lastError();
    static const char* modeName(LogMode mode);
    static const char* levelName(LogLevel level);

    /// Flush and close the file, reset mode to Off (ring is kept).
    static void shutdown();

private:
    struct State;
    static State& state();
    static void purgeOldFilesLocked(State& s, std::time_t now);
};

}  // namespace witchfinder
