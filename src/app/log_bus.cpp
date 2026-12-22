#include "app/log_bus.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <fstream>
#include <mutex>
#include <system_error>

namespace witchfinder {

namespace {

std::string formatLocal(const char* fmt, std::time_t when) {
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &when);
#else
    localtime_r(&when, &tm);
#endif
    char buf[64];
    if (std::strftime(buf, sizeof(buf), fmt, &tm) == 0) return {};
    return std::string(buf);
}

bool looksLikePerformanceLog(const std::filesystem::path& p) {
    const std::string name = p.filename().string();
    return name.rfind("performance-", 0) == 0 && p.extension() == ".log";
}

}  // namespace

struct LogBus::State {
    std::mutex mu;
    std::filesystem::path dir;
    std::filesystem::path filePath;
    std::ofstream file;
    std::string fileDay;
    LogMode mode = LogMode::Off;
    int keepDays = LogBus::kDefaultKeepDays;
    std::deque<LogEntry> entries;
    std::size_t dropped = 0;
    std::uint64_t rev = 0;
    std::string lastError;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    bool initialized = false;
};

LogBus::State& LogBus::state() {
    static State s;
    return s;
}

const char* LogBus::modeName(LogMode m) {
    switch (m) {
        case LogMode::Off: return "off";
        case LogMode::Brief: return "brief";
        case LogMode::Detailed: return "detailed";
    }
    return "off";
}

const char* LogBus::levelName(LogLevel lv) {
    switch (lv) {
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error: return "ERROR";
    }
    return "INFO";
}

void LogBus::purgeOldFilesLocked(State& s, std::time_t now) {
    if (s.dir.empty() || s.keepDays <= 0) return;
    std::error_code ec;
    const auto cutoff = std::chrono::system_clock::from_time_t(now) -
                        std::chrono::hours(24 * s.keepDays);
    for (const auto& de : std::filesystem::directory_iterator(s.dir, ec)) {
        if (ec) break;
        if (!de.is_regular_file(ec) || !looksLikePerformanceLog(de.path())) continue;
        std::error_code tec;
        const auto mtime = de.last_write_time(tec);
        if (tec) continue;
        const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(mtime);
        if (sys < cutoff) std::filesystem::remove(de.path(), tec);
    }
}

bool LogBus::init(const std::filesystem::path& logDir, int keepDays) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    if (s.file.is_open()) {
        s.file.flush();
        s.file.close();
    }
    s.mode = LogMode::Off;
    s.dir = logDir;
    s.keepDays = keepDays > 0 ? keepDays : kDefaultKeepDays;
    s.filePath.clear();
    s.fileDay.clear();
    s.entries.clear();
    s.dropped = 0;
    s.lastError.clear();
    s.initialized = !s.dir.empty();
    ++s.rev;
    if (s.dir.empty()) {
        s.lastError = "log directory is empty";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(s.dir, ec);
    if (ec) {
        s.lastError = "cannot create log directory: " + ec.message();
        return false;
    }
    const std::time_t now = std::time(nullptr);
    purgeOldFilesLocked(s, now);
    s.filePath = s.dir / ("performance-" + formatLocal("%Y-%m-%d", now) + ".log");
    return true;
}

bool LogBus::setMode(LogMode mode) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    if (mode == LogMode::Off) {
        if (s.file.is_open()) {
            s.file.flush();
            s.file.close();
        }
        s.mode = LogMode::Off;
        ++s.rev;
        return true;
    }
    if (s.dir.empty()) {
        s.lastError = "log directory is not configured";
        s.mode = LogMode::Off;
        ++s.rev;
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(s.dir, ec);
    if (ec) {
        s.lastError = "cannot create log directory: " + ec.message();
        s.mode = LogMode::Off;
        ++s.rev;
        return false;
    }
    const std::time_t now = std::time(nullptr);
    const std::string day = formatLocal("%Y-%m-%d", now);
    if (s.file.is_open() && s.fileDay == day) {
        s.mode = mode;
        ++s.rev;
        return true;
    }
    if (s.file.is_open()) {
        s.file.flush();
        s.file.close();
    }
    s.fileDay = day;
    s.filePath = s.dir / ("performance-" + day + ".log");
    s.file.open(s.filePath, std::ios::out | std::ios::app | std::ios::binary);
    if (!s.file.is_open()) {
        s.lastError = "cannot open log file: " + s.filePath.string();
        s.mode = LogMode::Off;
        ++s.rev;
        return false;
    }
    purgeOldFilesLocked(s, now);
    s.mode = mode;
    s.lastError.clear();
    ++s.rev;
    return true;
}

LogMode LogBus::mode() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    return s.mode;
}

bool LogBus::enabled() {
    return mode() != LogMode::Off;
}

void LogBus::log(LogLevel level, const std::string& message) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    if (s.mode == LogMode::Off) return;
    if (s.mode == LogMode::Brief && static_cast<int>(level) < static_cast<int>(LogLevel::Info)) return;

    const auto nowSteady = std::chrono::steady_clock::now();
    const double t = std::chrono::duration<double>(nowSteady - s.started).count();
    const std::time_t now = std::time(nullptr);
    LogEntry e;
    e.t = t;
    e.time = formatLocal("%H:%M:%S", now);
    e.level = level;
    e.text = message;
    s.entries.push_back(e);
    while (s.entries.size() > kMaxEntries) {
        s.entries.pop_front();
        ++s.dropped;
    }

    // Daily rollover: reopen the new day's file on the first entry of the day.
    if (s.file.is_open()) {
        const std::string day = formatLocal("%Y-%m-%d", now);
        if (day != s.fileDay) {
            s.file.flush();
            s.file.close();
            s.fileDay = day;
            s.filePath = s.dir / ("performance-" + day + ".log");
            s.file.open(s.filePath, std::ios::out | std::ios::app | std::ios::binary);
            if (!s.file.is_open()) s.lastError = "cannot open log file: " + s.filePath.string();
            else purgeOldFilesLocked(s, now);
        }
    } else if (!s.dir.empty()) {
        // A previous open/write failed; retry quietly so a transient error does
        // not permanently disable file output while the mode stays enabled.
        s.fileDay = formatLocal("%Y-%m-%d", now);
        s.filePath = s.dir / ("performance-" + s.fileDay + ".log");
        s.file.open(s.filePath, std::ios::out | std::ios::app | std::ios::binary);
        if (!s.file.is_open()) s.lastError = "cannot open log file: " + s.filePath.string();
    }
    if (s.file.is_open()) {
        const std::string line = "[" + formatLocal("%Y-%m-%d %H:%M:%S", now) + "] [" +
                                 levelName(level) + "] " + message + "\n";
        s.file.write(line.data(), static_cast<std::streamsize>(line.size()));
        s.file.flush();
        if (!s.file.good()) s.lastError = "failed writing log file: " + s.filePath.string();
    }
    ++s.rev;
}

void LogBus::debug(const std::string& m) { log(LogLevel::Debug, m); }
void LogBus::info(const std::string& m) { log(LogLevel::Info, m); }
void LogBus::warning(const std::string& m) { log(LogLevel::Warning, m); }
void LogBus::error(const std::string& m) { log(LogLevel::Error, m); }

std::vector<LogEntry> LogBus::snapshot() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    return std::vector<LogEntry>(s.entries.begin(), s.entries.end());
}

void LogBus::clear() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    s.entries.clear();
    s.dropped = 0;
    ++s.rev;
}

std::size_t LogBus::droppedCount() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    return s.dropped;
}

std::uint64_t LogBus::revision() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    return s.rev;
}

std::wstring LogBus::currentFile() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    if (!s.filePath.empty()) return s.filePath.wstring();
    if (s.dir.empty()) return {};
    const std::time_t now = std::time(nullptr);
    return (s.dir / ("performance-" + formatLocal("%Y-%m-%d", now) + ".log")).wstring();
}

std::wstring LogBus::directory() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    return s.dir.wstring();
}

std::string LogBus::lastError() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    return s.lastError;
}

void LogBus::shutdown() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mu);
    if (s.file.is_open()) {
        s.file.flush();
        s.file.close();
    }
    s.mode = LogMode::Off;
    ++s.rev;
}

}  // namespace witchfinder
