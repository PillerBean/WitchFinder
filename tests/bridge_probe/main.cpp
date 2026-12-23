// Headless QmlBridge regression probe for the v0.5.14 APP/UI fixes (APP-18).
// Built by tests/bridge_probe/CMakeLists.txt via tests/test_bridge_probe.ps1,
// not by the product build.  No window and no QML: QGuiApplication runs on the
// offscreen platform and the bridge's QML-facing properties/signals are driven
// directly.  Usage: wf_bridge_probe.exe --scenario <name>
// (WF_PROBE_CFG = isolated ini directory; the runner sets a fresh one per
// scenario so the real HKCU QSettings are never touched).
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QDate>
#include <QThread>
#include <QTimer>
#include <QVariantMap>
#include <QTextStream>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "app/log_bus.h"
#include "core/model/types.h"
#include "ui/i18n.h"
#include "ui/qml_bridge.h"

using namespace witchfinder;

static int g_checks = 0;
static int g_failed = 0;

static void check(bool ok, const char* label) {
    ++g_checks;
    if (!ok) ++g_failed;
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
}

static bool waitUntil(const std::function<bool()>& pred, int timeoutMs) {
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return pred();
}

static void resetSettings() {
    QSettings s(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    s.clear();
    s.sync();
}

static void setSetting(const QString& key, const QVariant& value) {
    QSettings s(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    s.setValue(key, value);
    s.sync();
}

static QVariant getSetting(const QString& key, const QVariant& def = QVariant()) {
    QSettings s(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    return s.value(key, def);
}

static QString translated(const QString& key) {
    return I18n::t(key);
}

// ---------------------------------------------------------------------------
// APP-01: gpuChanged must fire on every transition that changes gpuActive /
// gpuSelectable (platform, Java search tier, mode, GPU on/off, probe lifecycle).
// ---------------------------------------------------------------------------
static int scenarioGpuSignals() {
    resetSettings();
    setSetting("search/gpuEnabled", true);
    setSetting("search/platform", 0);
    setSetting("search/javaSearchMode", 0);
    setSetting("ui/language", "zh_CN");
    I18n::instance().initialize();
    I18n::instance().load("zh_CN");

    QmlBridge bridge;
    int changes = 0;
    QObject::connect(&bridge, &QmlBridge::gpuChanged, [&changes]() { ++changes; });
    QElapsedTimer probeClock;
    probeClock.start();
    const bool probed = waitUntil([&bridge]() { return !bridge.gpuProbing(); }, 30000);
    const qint64 probeMs = probeClock.elapsed();
    std::printf("info: probe finished=%d in %lld ms; gpuAvailable=%d gpuActive=%d gpuSelectable=%d\n",
                probed ? 1 : 0, static_cast<long long>(probeMs), bridge.gpuAvailable() ? 1 : 0,
                bridge.gpuActive() ? 1 : 0, bridge.gpuSelectable() ? 1 : 0);
    check(probed, "gpu probe completed within 30 s");
    check(bridge.gpuChecked() && bridge.gpuAvailable(), "gpuChecked + gpuAvailable after successful probe");
    check(bridge.gpuActive() && bridge.gpuSelectable(), "initial state: gpuActive + gpuSelectable true");

    struct Step {
        const char* name;
        std::function<void()> fn;
        bool expectActive;
        bool expectSelectable;
        int expectDelta;
    };
    const std::vector<Step> steps = {
        {"setJavaSearchMode(1)", [&] { bridge.setJavaSearchMode(1); }, false, false, 1},
        {"setJavaSearchMode(0)", [&] { bridge.setJavaSearchMode(0); }, true, true, 1},
        {"setPlatform(1) Bedrock", [&] { bridge.setPlatform(1); }, false, false, 1},
        {"setPlatform(0) Java", [&] { bridge.setPlatform(0); }, true, true, 1},
        {"setMode(1)", [&] { bridge.setMode(1); }, false, false, 1},
        {"setMode(0)", [&] { bridge.setMode(0); }, true, true, 1},
        // gpuSelectable() stays true when the switch is merely off (it means
        // "GPU can be selected here", the switch stays clickable to re-enable).
        {"setGpuEnabled(false)", [&] { bridge.setGpuEnabled(false); }, false, true, 1},
    };
    for (const Step& s : steps) {
        const int before = changes;
        s.fn();
        QCoreApplication::processEvents();
        const int delta = changes - before;
        std::printf("step %-24s gpuChanged+%d active=%d selectable=%d\n", s.name, delta,
                    bridge.gpuActive() ? 1 : 0, bridge.gpuSelectable() ? 1 : 0);
        check(delta == s.expectDelta, (std::string(s.name) + ": emits gpuChanged exactly once").c_str());
        check(bridge.gpuActive() == s.expectActive, (std::string(s.name) + ": gpuActive matches").c_str());
        check(bridge.gpuSelectable() == s.expectSelectable,
              (std::string(s.name) + ": gpuSelectable matches").c_str());
    }

    // Re-enable: probing immediately makes gpuActive false (one emit), then the
    // finished probe emits once more and gpuActive returns to true.
    {
        const int before = changes;
        bridge.setGpuEnabled(true);
        const int firstDelta = changes - before;
        const bool probingNow = bridge.gpuProbing();
        const bool activeWhileProbing = bridge.gpuActive();
        check(firstDelta == 1 && probingNow && !activeWhileProbing,
              "setGpuEnabled(true): probing state emitted immediately (gpuActive false)");
        const bool done = waitUntil([&bridge]() { return !bridge.gpuProbing(); }, 30000);
        const int secondDelta = changes - before - firstDelta;
        std::printf("step re-enable probe: firstDelta=%d secondDelta=%d active=%d\n", firstDelta,
                    secondDelta, bridge.gpuActive() ? 1 : 0);
        check(done && secondDelta == 1 && bridge.gpuActive() && bridge.gpuSelectable(),
              "probe finish emits gpuChanged exactly once and restores gpuActive");
    }

    std::printf("info: total gpuChanged emissions observed = %d\n", changes);
    bridge.shutdown();
    return g_failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// APP-03 / APP-04 / APP-19 / APP-02: saved/env locale and WITCHFINDER_LOG*
// hooks are in effect for the very first log line and for the initial probe;
// startup/GPU messages are localised; DEBUG events appear only in Detailed.
// ---------------------------------------------------------------------------
static int scenarioStartupLog() {
    resetSettings();
    setSetting("search/gpuEnabled", true);
    setSetting("logging/enabled", false);
    setSetting("logging/mode", "brief");
    // Saved locale zh_CN: WITCHFINDER_LOCALE=en (when set) must beat it; the
    // saved-locale scenario instead presets savedLocale=en and leaves env unset.
    setSetting("ui/language", "zh_CN");
    if (qEnvironmentVariableIsSet("WF_SAVED_LOCALE")) {
        setSetting("ui/language", qEnvironmentVariable("WF_SAVED_LOCALE"));
    }
    I18n::instance().initialize();  // mimics main(): system language first
    const QString beforeLocale = I18n::instance().currentLocale();
    std::printf("info: before bridge: locale=%s envLocale=%s log=%d logMode=%d\n",
                beforeLocale.toUtf8().constData(),
                qEnvironmentVariableIsSet("WITCHFINDER_LOCALE")
                    ? qEnvironmentVariable("WITCHFINDER_LOCALE").toUtf8().constData()
                    : "(unset)",
                qEnvironmentVariableIsSet("WITCHFINDER_LOG") ? qEnvironmentVariableIntValue("WITCHFINDER_LOG") : -1,
                qEnvironmentVariableIsSet("WITCHFINDER_LOG_MODE") ? 1 : 0);

    // The daily log file is append-only across runs; start from a clean file so
    // the DEBUG-vs-Brief assertion only sees entries from this run.
    const QString logDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                           QStringLiteral("/logs");
    const QString todayLog =
        logDir + QStringLiteral("/performance-") + QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")) +
        QStringLiteral(".log");
    QFile::remove(todayLog);

    QmlBridge bridge;
    const QString expectLocale = qEnvironmentVariable("WF_EXPECT_LOCALE", "en");
    const bool expectDetailed = qEnvironmentVariable("WF_EXPECT_MODE", "brief") == QStringLiteral("detailed");
    check(bridge.locale() == expectLocale, "effective locale matches expectation at construction");
    check(bridge.logEnabled(), "WITCHFINDER_LOG=1 is in effect inside the constructor");
    check(bridge.logMode() == (expectDetailed ? 1 : 0), "WITCHFINDER_LOG_MODE is in effect inside the constructor");
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOCALE")) {
        check(getSetting("ui/language").toString() == expectLocale,
              "WITCHFINDER_LOCALE is persisted like setLocale() used to do");
    }

    const std::vector<LogEntry> snap = LogBus::snapshot();
    std::printf("info: snapshot entries=%d\n", static_cast<int>(snap.size()));
    check(snap.size() >= 2, "startup log has at least two entries");
    const QString startupExpected = translated("WitchFinder v%1 启动 · 界面语言 %2 · 逻辑核心 %3 · GPU 偏好 %4")
                                        .arg(QString::fromLatin1(kAppVersion))
                                        .arg(expectLocale)
                                        .arg(static_cast<int>(std::max(1u, std::thread::hardware_concurrency())))
                                        .arg(translated("已开启"));
    const QString gpuStartExpected = translated("GPU 检测开始");
    const bool firstIsStartup = !snap.empty() && QString::fromStdString(snap[0].text) == startupExpected &&
                                snap[0].level == LogLevel::Info;
    check(firstIsStartup, "first log line is the localised startup line with the correct locale field");
    if (!snap.empty() && !firstIsStartup) {
        std::printf("  got[0]: %s\n  want  : %s\n", snap[0].text.c_str(), startupExpected.toUtf8().constData());
    }
    const bool firstIsLocalised = !snap.empty() &&
                                  QString::fromStdString(snap[0].text).contains(QStringLiteral("UI language en")) &&
                                  !QString::fromStdString(snap[0].text).contains(QStringLiteral("界面语言"));
    check(firstIsLocalised, "startup line is English for the English locale (locale field = en)");

    int gpuStartIndex = -1;
    int firstDebug = -1;
    int debugCount = 0;
    for (int i = 0; i < static_cast<int>(snap.size()); ++i) {
        const QString text = QString::fromStdString(snap[i].text);
        if (gpuStartIndex < 0 && text == gpuStartExpected && snap[i].level == LogLevel::Info) gpuStartIndex = i;
        if (snap[i].level == LogLevel::Debug) {
            ++debugCount;
            if (firstDebug < 0) firstDebug = i;
        }
    }
    std::printf("info: gpuStartIndex=%d debugCount=%d firstDebug=%d\n", gpuStartIndex, debugCount, firstDebug);
    check(gpuStartIndex >= 0, "GPU detection start line is localised and captured");
    if (expectDetailed) {
        int debugAfterGpuStart = 0;
        for (int i = gpuStartIndex + 1; i < static_cast<int>(snap.size()); ++i) {
            if (snap[i].level == LogLevel::Debug) ++debugAfterGpuStart;
        }
        check(debugCount >= 3, "Detailed: real DEBUG events captured from startup/GPU probe");
        check(debugAfterGpuStart >= 2, "Detailed: DEBUG events follow the GPU-start INFO line");
        bool sawProbeDebug = false;
        for (const LogEntry& e : snap) {
            if (e.level == LogLevel::Debug &&
                QString::fromStdString(e.text).contains(QStringLiteral("background preflight submitted"))) {
                sawProbeDebug = true;
            }
        }
        check(sawProbeDebug, "Detailed: GPU background-preflight DEBUG event present");
        // The filter combo "All" vs "INFO+" now really differs because of the
        // real DEBUG events (APP-02).
        bridge.setLogFilter(1);
        const bool infoHidesDebug = !bridge.logText().contains(QStringLiteral("[DEBUG]"));
        const bool infoKeepsInfo = bridge.logText().contains(QStringLiteral("[INFO]"));
        bridge.setLogFilter(0);
        const bool allShowsDebug = bridge.logText().contains(QStringLiteral("[DEBUG]"));
        check(infoHidesDebug && infoKeepsInfo, "filter 信息+ hides DEBUG lines and keeps INFO lines");
        check(allShowsDebug, "filter 全部 includes DEBUG lines (differs from 信息+)");
    } else {
        check(debugCount == 0, "Brief: no DEBUG events in the ring");
    }

    // File capture: the still-open log file must already contain the startup
    // and GPU-start lines (written synchronously per entry).
    const QString logFile = QString::fromStdWString(LogBus::currentFile());
    QFile f(logFile);
    bool fileHasStartup = false;
    bool fileHasGpuStart = false;
    bool fileHasDebug = false;
    if (f.open(QIODevice::ReadOnly)) {
        const QString content = QString::fromUtf8(f.readAll());
        fileHasStartup = content.contains(startupExpected);
        fileHasGpuStart = content.contains(gpuStartExpected);
        fileHasDebug = content.contains(QStringLiteral("[DEBUG]"));
    }
    std::printf("info: logFile=%s size=%lld\n", logFile.toUtf8().constData(),
                static_cast<long long>(QFileInfo(logFile).size()));
    check(fileHasStartup, "WITCHFINDER_LOG=1 file contains the startup line");
    check(fileHasGpuStart, "WITCHFINDER_LOG=1 file contains the GPU detection start line");
    check(fileHasDebug == expectDetailed, "file contains DEBUG lines iff Detailed mode");

    const QString welcomeExpected =
        translated("WitchFinder 命令终端\n输入 help 查看命令；↑↓ 历史，Tab 补全。\n");
    check(bridge.terminalBuffer() == welcomeExpected,
          "terminal welcome uses the startup locale (WITCHFINDER_LOCALE / saved locale)");

    const bool done = waitUntil([&bridge]() { return !bridge.gpuProbing(); }, 30000);
    check(done, "initial probe finished");
    bridge.shutdown();
    return g_failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// APP-11: runtime language switch re-translates only the still-initial welcome.
// ---------------------------------------------------------------------------
static int scenarioWelcome() {
    resetSettings();
    setSetting("search/gpuEnabled", false);
    setSetting("ui/language", "en");
    I18n::instance().initialize();
    I18n::instance().load("en");
    const QString welcomeKey = "WitchFinder 命令终端\n输入 help 查看命令；↑↓ 历史，Tab 补全。\n";

    {
        QmlBridge bridge;
        const QString welcomeEn = translated(welcomeKey);
        check(bridge.terminalBuffer() == welcomeEn, "saved-locale en: welcome is English");
        check(bridge.setLocale("zh_CN"), "setLocale(zh_CN) succeeds");
        const QString welcomeZh = translated(welcomeKey);
        check(welcomeZh != welcomeEn, "welcome translations differ between en and zh_CN");
        check(bridge.terminalBuffer() == welcomeZh,
              "runtime switch with no user input re-renders the welcome");
        check(welcomeZh.contains(QStringLiteral("命令终端")), "re-rendered welcome is Chinese");
        // User input freezes the welcome.
        const QString help = bridge.runCommand("help");
        check(!help.isEmpty(), "help command returns output");
        check(bridge.setLocale("en"), "setLocale(en) succeeds after user input");
        check(bridge.terminalBuffer() == welcomeZh,
              "after user input the old welcome buffer is preserved (transcript not rewritten)");
        // clear: empty and no welcome resurrection on a later switch.
        bridge.runCommand("clear");
        check(bridge.terminalBuffer().isEmpty(), "clear empties terminalBuffer");
        bridge.setLocale("zh_CN");
        check(bridge.terminalBuffer().isEmpty(), "after clear a language switch does not re-add a welcome");
    }
    {
        // resetPreferences language path (Bedrock avoids the GPU probe).
        resetSettings();
        setSetting("search/gpuEnabled", false);
        setSetting("ui/language", "en");
        setSetting("search/platform", 1);
        I18n::instance().initialize();
        I18n::instance().load("en");
        QmlBridge bridge;
        bridge.setPlatform(1);
        check(bridge.setLocale("en") || bridge.locale() == "en", "en locale active before reset");
        const bool resetOk = bridge.resetPreferences();
        const QString after = bridge.terminalBuffer();
        const QString expected = translated(welcomeKey);
        std::printf("info: resetPreferences=%d locale=%s welcome-len=%d\n", resetOk ? 1 : 0,
                    bridge.locale().toUtf8().constData(), static_cast<int>(after.size()));
        check(resetOk, "resetPreferences succeeds on Bedrock");
        check(after == expected, "resetPreferences re-renders the welcome in the system language");
    }
    return g_failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// APP-12: switching platform validates the radius loaded for the new platform.
// ---------------------------------------------------------------------------
static int scenarioRadiusSwitch() {
    resetSettings();
    setSetting("search/gpuEnabled", false);
    setSetting("search/platform", 0);
    setSetting("search/seed", "1");
    setSetting("search/centerX", "123");
    setSetting("search/centerZ", "-456");
    setSetting("search/radiusJava", "100000");
    setSetting("search/radiusBedrock", "");  // corrupt / cleared on the other platform
    setSetting("ui/language", "zh_CN");
    I18n::instance().initialize();
    I18n::instance().load("zh_CN");

    QmlBridge bridge;
    bridge.setSeed("1");  // seeds are not persisted; set it in-session
    check(bridge.platform() == 0 && bridge.radius() == "100000", "startup: Java radius 100000");
    check(bridge.startBlockReason().isEmpty(), "startup: valid Java scope can start");

    bridge.setPlatform(1);
    std::printf("info: Java->Bedrock with saved '' -> radius=%s block=%s\n",
                bridge.radius().toUtf8().constData(),
                bridge.startBlockReason().toUtf8().constData());
    check(bridge.radius() == "262144", "empty saved Bedrock radius falls back to the default");
    check(bridge.startBlockReason().isEmpty(), "repaired Bedrock scope can start (not blocked)");
    check(getSetting("search/radiusBedrock").toString() == "262144", "repaired radius is persisted");

    bridge.setPlatform(0);
    check(bridge.radius() == "100000", "switch back restores the valid saved Java radius");
    check(bridge.centerX() == "123" && bridge.centerZ() == "-456", "center is preserved across switches");

    bridge.setPlatform(1);
    bridge.setRadius("30000000");  // valid Java input, but > Bedrock cap
    bridge.setPlatform(0);
    check(bridge.radius() == "100000", "switching away keeps the valid Java radius");
    bridge.setPlatform(1);
    std::printf("info: Java->Bedrock with saved '30000000' -> radius=%s block=%s\n",
                bridge.radius().toUtf8().constData(), bridge.startBlockReason().toUtf8().constData());
    check(bridge.radius() == "262144", "out-of-range saved Bedrock radius falls back to the default");
    check(bridge.startBlockReason().isEmpty(),
          "out-of-range radius does not block start after the switch");

    bridge.setPlatform(0);
    bridge.setRadius("5000000");  // valid Java radius (> Bedrock cap)
    bridge.setPlatform(1);
    check(bridge.radius() == "262144", "Bedrock incoming radius (262144) stays valid");
    bridge.setPlatform(0);
    check(bridge.radius() == "5000000", "large but legal Java radius is preserved (5,000,000)");

    bridge.setRadius("abc");
    bridge.setPlatform(1);
    bridge.setPlatform(0);
    bridge.setPlatform(1);
    std::printf("info: Java->Bedrock with saved 'abc' -> radius=%s block=%s\n",
                bridge.radius().toUtf8().constData(), bridge.startBlockReason().toUtf8().constData());
    check(bridge.radius() == "262144", "non-numeric saved radius falls back to the default");
    check(bridge.startBlockReason().isEmpty(), "non-numeric radius does not leave a blocked scope");
    check(bridge.centerX() == "123" && bridge.centerZ() == "-456", "center still preserved");
    return g_failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// APP-14: feedback ring + "copy all" text are capped together at 2000.
// ---------------------------------------------------------------------------
static int scenarioFeedbackCap() {
    resetSettings();
    setSetting("search/gpuEnabled", false);
    setSetting("ui/language", "zh_CN");
    I18n::instance().initialize();
    I18n::instance().load("zh_CN");
    QmlBridge bridge;
    QElapsedTimer t;
    t.start();
    const int total = 2105;
    for (int i = 0; i < total; ++i) bridge.runCommand(QStringLiteral("bogus%1").arg(i));
    const qint64 ms = t.elapsed();
    const QVariantList entries = bridge.feedbackEntries();
    const QString log = bridge.feedbackLog();
    const QStringList lines = log.split(QLatin1Char('\n'));
    std::printf("info: %d unknown commands in %lld ms; entries=%d lines=%d warn=%d err=%d logBytes=%d\n",
                total, static_cast<long long>(ms), static_cast<int>(entries.size()),
                static_cast<int>(lines.size()), bridge.feedbackWarningCount(),
                bridge.feedbackErrorCount(), static_cast<int>(log.size()));
    check(entries.size() == QmlBridge::kFeedbackMaxEntries, "feedbackEntries capped at 2000");
    check(lines.size() == QmlBridge::kFeedbackMaxEntries, "feedbackLog 'copy all' has exactly 2000 lines");
    check(bridge.feedbackWarningCount() == QmlBridge::kFeedbackMaxEntries && bridge.feedbackErrorCount() == 0,
          "warning count describes the entries still shown");
    check(!entries.isEmpty() && lines.size() == entries.size(), "entry/log line counts match");
    const QString firstMsg = entries.first().toMap().value(QStringLiteral("message")).toString();
    const QString lastMsg = entries.last().toMap().value(QStringLiteral("message")).toString();
    check(firstMsg.contains(QStringLiteral("bogus105")) && lines.first().contains(firstMsg),
          "oldest surviving entry is #105 and is the first copied line");
    check(lastMsg.contains(QStringLiteral("bogus2104")) && lines.last().contains(lastMsg),
          "newest entry #2104 is the last copied line");
    check(!log.contains(QStringLiteral("bogus104。")) && !log.contains(QStringLiteral("bogus0。")),
          "dropped entries are absent from the copied log");
    // Mixed-locale ring: old lines were formatted in zh_CN, new ones in en; the
    // exact stored lines must still be removed in lockstep with the entries.
    bridge.setLocale("en");
    for (int i = 0; i < 10; ++i) bridge.runCommand(QStringLiteral("extra%1").arg(i));
    const QVariantList mixedEntries = bridge.feedbackEntries();
    const QStringList mixedLines = bridge.feedbackLog().split(QLatin1Char('\n'));
    check(mixedEntries.size() == QmlBridge::kFeedbackMaxEntries &&
              mixedLines.size() == QmlBridge::kFeedbackMaxEntries,
          "mixed-locale ring stays capped at 2000 entries/lines");
    check(mixedEntries.first().toMap().value(QStringLiteral("message")).toString().contains(QStringLiteral("bogus115")) &&
              mixedLines.first().contains(mixedEntries.first().toMap().value(QStringLiteral("message")).toString()) &&
              mixedLines.last().contains(QStringLiteral("extra9")),
          "mixed-locale trim removes the 10 oldest lines and keeps the 10 new ones");
    bridge.clearFeedback();
    check(bridge.feedbackEntries().isEmpty() && bridge.feedbackLog().isEmpty() &&
              bridge.feedbackWarningCount() == 0,
          "clearFeedback clears entries, log and counts");
    return g_failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// APP-15: terminal seed while running + blocked-start errorKind parity.
// ---------------------------------------------------------------------------
static int scenarioSeedRunning() {
    resetSettings();
    setSetting("search/gpuEnabled", false);
    setSetting("search/seed", "12345");
    setSetting("search/radius", "262144");
    setSetting("ui/language", "zh_CN");
    I18n::instance().initialize();
    I18n::instance().load("zh_CN");
    QmlBridge bridge;
    bridge.setSeed("12345");  // seeds are not persisted; set it in-session

    bridge.start();
    check(bridge.running(), "search starts (running true immediately)");
    const QString runningReply = bridge.runCommand("seed 999");
    const QString runningExpected = translated("搜索进行中，暂时不能修改种子。");
    std::printf("info: running seed reply is expected=%d seed=%s\n",
                runningReply == runningExpected ? 1 : 0, bridge.seed().toUtf8().constData());
    check(runningReply == runningExpected, "seed while running returns the explicit running message");
    check(bridge.seed() == "12345", "seed is unchanged while the search runs");
    bridge.cancel();
    const bool finished = waitUntil([&bridge]() { return !bridge.running() && !bridge.cancelling(); }, 15000);
    check(finished, "search cancels/finishes");
    const QString idleReply = bridge.runCommand("seed 999");
    const QString idleExpected = translated("世界种子已设为 %1。").arg("999");
    check(idleReply == idleExpected && bridge.seed() == "999", "seed works again once idle");

    // Blocked terminal start must set errorKind like start() does.
    bridge.setSeed("");
    bridge.clearError();
    const QString emptyReply = bridge.runCommand("start");
    std::printf("info: blocked start reply=%s errorKind=%s\n", emptyReply.toUtf8().constData(),
                bridge.errorKind().toUtf8().constData());
    check(bridge.errorKind() == "invalidSeed", "blocked terminal start (empty seed) sets errorKind=invalidSeed");
    bridge.setSeed("abc");
    bridge.clearError();
    bridge.runCommand("start");
    check(bridge.errorKind() == "invalidSeed", "blocked terminal start (invalid seed) sets errorKind=invalidSeed");
    bridge.clearError();
    bridge.setSeed("");
    bridge.start();
    check(bridge.errorKind() == "invalidSeed", "start() and terminal start agree on errorKind");
    return g_failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// APP-16: shutdown/destructor while the GPU probe is in flight must return
// promptly and the detached worker must not touch the destroyed bridge.
// ---------------------------------------------------------------------------
static int scenarioProbeClose() {
    resetSettings();
    setSetting("search/gpuEnabled", true);
    setSetting("ui/language", "zh_CN");
    I18n::instance().initialize();
    I18n::instance().load("zh_CN");
    qint64 shutdownMs = -1;
    qint64 destructorMs = -1;
    bool probingAtStart = false;
    bool cleared = false;
    QElapsedTimer total;
    total.start();
    qint64 constructMs = 0;
    qint64 atEndMs = 0;
    {
        QmlBridge* bridge = new QmlBridge();
        constructMs = total.elapsed();
        probingAtStart = bridge->gpuProbing();
        QElapsedTimer t;
        t.start();
        bridge->shutdown();
        shutdownMs = t.elapsed();
        cleared = !bridge->gpuProbing();
        QElapsedTimer d;
        d.start();
        delete bridge;
        destructorMs = d.elapsed();
    }
    atEndMs = total.elapsed();
    bool amdHook = false;
#ifdef _WIN32
    amdHook = GetModuleHandleW(L"amdihk64.dll") != nullptr;
#endif
    std::printf("info: probingAtStart=%d constructMs=%lld shutdownMs=%lld destructorMs=%lld atEndMs=%lld amdihk64=%d\n",
                probingAtStart ? 1 : 0, static_cast<long long>(constructMs),
                static_cast<long long>(shutdownMs), static_cast<long long>(destructorMs),
                static_cast<long long>(atEndMs), amdHook ? 1 : 0);
    check(probingAtStart, "probe was in flight when closing");
    check(cleared, "shutdown() clears gpuProbing");
    check(shutdownMs >= 0 && shutdownMs < 500, "shutdown() returns quickly during a GPU probe (<500 ms)");
    check(destructorMs >= 0 && destructorMs < 500, "destructor returns quickly during a GPU probe (<500 ms)");
    std::printf("RESULT probe-close checks=%d failed=%d\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}

static int scenarioProbeDestroy() {
    resetSettings();
    setSetting("search/gpuEnabled", true);
    setSetting("ui/language", "zh_CN");
    I18n::instance().initialize();
    I18n::instance().load("zh_CN");
    qint64 destructorMs = -1;
    bool probingAtStart = false;
    {
        QmlBridge* bridge = new QmlBridge();
        probingAtStart = bridge->gpuProbing();
        QElapsedTimer d;
        d.start();
        // no shutdown(): the destructor itself must abandon + detach the probe
        delete bridge;
        destructorMs = d.elapsed();
    }
    std::printf("info: probingAtStart=%d destructorMs=%lld; sleeping 3000 ms so the detached worker finishes...\n",
                probingAtStart ? 1 : 0, static_cast<long long>(destructorMs));
    check(probingAtStart, "probe was in flight when the bridge was destroyed");
    check(destructorMs < 500, "destructor without shutdown() returns quickly (<500 ms)");
    QThread::msleep(3000);
    std::printf("info: still alive after 3 s (detached worker finished without touching the bridge)\n");
    check(true, "no crash after the detached GPU worker has completed");
    return g_failed == 0 ? 0 : 1;
}

static int scenarioProbeTime() {
    resetSettings();
    setSetting("search/gpuEnabled", true);
    setSetting("ui/language", "zh_CN");
    I18n::instance().initialize();
    I18n::instance().load("zh_CN");
    QElapsedTimer t;
    t.start();
    QmlBridge bridge;
    const bool done = waitUntil([&bridge]() { return !bridge.gpuProbing(); }, 60000);
    std::printf("info: full probe duration=%lld ms done=%d available=%d\n", static_cast<long long>(t.elapsed()),
                done ? 1 : 0, bridge.gpuAvailable() ? 1 : 0);
    check(done, "gpu probe completes");
    bridge.shutdown();
    return g_failed == 0 ? 0 : 1;
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("PillerBean"));
    QCoreApplication::setApplicationName(QStringLiteral("WitchFinder"));
    QCoreApplication::setApplicationVersion(QString::fromLatin1(kAppVersion));

    // Isolated settings (ini under WF_PROBE_CFG) and qttest paths: never touch
    // the real HKCU registry / user log directory.
    const QString cfgDir = qEnvironmentVariable("WF_PROBE_CFG", QDir::tempPath() + "/wf-app-probe-cfg");
    QDir().mkpath(cfgDir);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, cfgDir);
    QStandardPaths::setTestModeEnabled(true);

    QString scenario;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == QStringLiteral("--scenario")) scenario = args[i + 1];
    }
    if (scenario.isEmpty()) {
        std::printf("usage: wf_bridge_probe --scenario <gpu-signals|startup-log|welcome|radius-switch|feedback-cap|seed-running|probe-close|probe-destroy|probe-time>\n");
        return 2;
    }
    int rc = 2;
    if (scenario == "gpu-signals") rc = scenarioGpuSignals();
    else if (scenario == "startup-log") rc = scenarioStartupLog();
    else if (scenario == "welcome") rc = scenarioWelcome();
    else if (scenario == "radius-switch") rc = scenarioRadiusSwitch();
    else if (scenario == "feedback-cap") rc = scenarioFeedbackCap();
    else if (scenario == "seed-running") rc = scenarioSeedRunning();
    else if (scenario == "probe-close") rc = scenarioProbeClose();
    else if (scenario == "probe-destroy") rc = scenarioProbeDestroy();
    else if (scenario == "probe-time") rc = scenarioProbeTime();
    else std::printf("unknown scenario: %s\n", scenario.toUtf8().constData());
    std::printf("RESULT scenario=%s checks=%d failed=%d rc=%d\n", scenario.toUtf8().constData(), g_checks,
                g_failed, rc);
    return rc;
}
