#include "ui/qml_bridge.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTime>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

#include "app/log_bus.h"
#include "core/search/bedrock_mechanics.h"
#include "core/gpu/java263_opencl.h"
#include "core/worldgen/biome_map.h"
#include "core/worldgen/version_registry.h"
#include "ui/i18n.h"
#include "ui/resource_monitor.h"

namespace witchfinder {
namespace {

std::string logUtf8(const QString& text) {
    return text.toUtf8().toStdString();
}

// Debug events are only composed when the diagnostic log is in Detailed mode:
// the mode check short-circuits before I18n::t / QString formatting, so the
// default (log off) and Brief paths pay nothing for them (APP-02).
template <typename F>
void debugLog(F&& buildMessage) {
    if (LogBus::mode() != LogMode::Detailed) return;
    LogBus::debug(logUtf8(buildMessage()));
}

// One generic "setting changed" DEBUG event for the workbench/appearance
// setters (APP-02). Values are passed already rendered by the caller.
void logSettingChange(const char* name, const QString& oldValue, const QString& newValue) {
    if (LogBus::mode() != LogMode::Detailed) return;
    const QString from = oldValue.isEmpty() ? QStringLiteral("<empty>") : oldValue;
    const QString to = newValue.isEmpty() ? QStringLiteral("<empty>") : newValue;
    LogBus::debug(logUtf8(I18n::t("设置变更：%1 · %2 → %3")
                              .arg(QString::fromLatin1(name))
                              .arg(from)
                              .arg(to)));
}

// Pre-1.20.50 Bedrock 96-block horizontal spawn limit (MCPE-102197) applies
// to these whole version groups (1.16-1.17.41, 1.18, 1.19). The mixed
// 1.20-1.21.44 group stays on the modern model (1.20.50+); see
// bedrockSpawnHint() and docs/research.
bool isPre12050Group(const VersionInfo* info) {
    return info != nullptr && info->bedrockIndex >= 7 && info->bedrockIndex <= 9;
}

// All Java groups (ids 0..6 plus B-003 older ids 7..10 = 1.20–1.18) use the
// native exact predictor/search path; no Java version remains on the pure
// cubiomes approximation.
bool javaNativeExactSupported(int versionId) {
    return versionId >= 0 && versionId <= 10;
}

BedrockSpawnModel resolveBedrockSpawnModel(const VersionInfo* info, int simDistance) {
    return bedrockSpawnModel(info ? info->legacySpawn : false, simDistance,
                             isPre12050Group(info));
}

QString systemLocaleCode() {
    const QString name = QLocale::system().name();
    if (name.startsWith(QStringLiteral("zh_TW")) || name.startsWith(QStringLiteral("zh_HK")) ||
        name.startsWith(QStringLiteral("zh_MO"))) {
        return QStringLiteral("zh_TW");
    }
    if (name.startsWith(QStringLiteral("zh"))) return QStringLiteral("zh_CN");
    return QStringLiteral("en");
}

bool versionGreater(const QString& candidate, const QString& current) {
    auto nums = [](QString s) {
        s = s.trimmed();
        if (s.startsWith(QLatin1Char('v')) || s.startsWith(QLatin1Char('V'))) s.remove(0, 1);
        const int dash = s.indexOf(QLatin1Char('-'));
        if (dash >= 0) s = s.left(dash);
        QList<int> out;
        for (const QString& part : s.split(QLatin1Char('.'))) {
            bool ok = false;
            const int n = part.toInt(&ok);
            out << (ok ? n : 0);
        }
        while (out.size() < 3) out << 0;
        return out;
    };
    const QList<int> a = nums(candidate);
    const QList<int> b = nums(current);
    for (int i = 0; i < std::max(a.size(), b.size()); ++i) {
        const int x = i < a.size() ? a[i] : 0;
        const int y = i < b.size() ? b[i] : 0;
        if (x != y) return x > y;
    }
    return false;
}

QString formatCount(qint64 value) {
    const QString raw = QString::number(value);
    const bool negative = raw.startsWith(QLatin1Char('-'));
    const QString digits = negative ? raw.mid(1) : raw;
    QString out;
    for (int i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += QLatin1Char(',');
        out += digits.at(i);
    }
    return negative ? QLatin1Char('-') + out : out;
}

/// Accepts plain integers plus the thousands separators users naturally type
/// (commas, underscores and spaces). Returns false for an empty/Garbage input.
bool parseHumanInt(const QString& text, qint64& out) {
    QString s = text.trimmed();
    s.remove(QLatin1Char(','));
    s.remove(QLatin1Char('_'));
    s.remove(QLatin1Char(' '));
    s.remove(QLatin1Char('\t'));
    if (s.isEmpty()) return false;
    std::int64_t v = 0;
    if (!parseBlockInt(s.toStdString(), v)) return false;
    out = static_cast<qint64>(v);
    return true;
}

// APP-12: a persisted radius is only usable for the platform it belongs to if
// it parses as a non-negative integer within that platform's own cap.
bool validRadiusForPlatform(const QString& text, int platform, qint64* value = nullptr) {
    if (platform != 0 && platform != 1) return false;
    qint64 rad = 0;
    if (!parseHumanInt(text, rad) || rad < 0) return false;
    if (rad > radiusMaxForPlatform(platform == 0 ? Platform::Java : Platform::Bedrock)) return false;
    if (value) *value = rad;
    return true;
}

QString platformName(Platform p) {
    return p == Platform::Bedrock ? QStringLiteral("Bedrock") : QStringLiteral("Java");
}

QVariantMap defaultCoverageMap(const BedrockSpawnModel& model, const QString& versionLabel,
                              int totalHuts = 0) {
    QVariantMap m;
    m.insert(QStringLiteral("valid"), false);
    m.insert(QStringLiteral("count"), 0);
    m.insert(QStringLiteral("centerX"), 0);
    m.insert(QStringLiteral("centerZ"), 0);
    m.insert(QStringLiteral("huts"), QVariantList{});
    m.insert(QStringLiteral("totalHuts"), totalHuts);
    m.insert(QStringLiteral("innerRadius"), model.innerRadius);
    m.insert(QStringLiteral("outerRadius"), model.outerRadius);
    m.insert(QStringLiteral("simDistance"), model.simDistance);
    m.insert(QStringLiteral("chunkLimit"), model.chunkTaxicabLimit);
    m.insert(QStringLiteral("legacySpawn"), model.legacySpawn);
    m.insert(QStringLiteral("versionLabel"), versionLabel);
    return m;
}

}  // namespace

// Shared hand-off between QmlBridge and an in-flight GPU probe worker (APP-16).
// The worker never dereferences the bridge directly: it may only queue its
// result while holding the gate mutex and while the bridge is still attached,
// so a window close / destructor can abandon the probe without a
// use-after-free. A detached worker keeps only this shared state alive.
struct GpuProbeGate {
    std::mutex mu;
    QmlBridge* bridge = nullptr;
    bool abandoned = false;
    std::atomic<bool> running{false};
};

QmlBridge::QmlBridge(QObject* parent) : QObject(parent) {
    lastLogMilestone_ = -1;
    lastCoveragePhase_ = false;

    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    dark_ = settings.value(QStringLiteral("ui/theme"), QStringLiteral("light")).toString() ==
            QStringLiteral("dark");
    threadSetting_ = std::clamp(
        settings.value(QStringLiteral("search/threadSetting"), 0).toInt(), 0, hardwareThreads());
    // GPU detection is a real on-demand step: it runs when a saved GPU
    // preference is restored at startup, and again every time the user tries
    // to switch GPU on.  Until the full preflight (device + context + all
    // kernels) passes, the effective GPU mode stays off / start is blocked.
    // If a switch attempt fails, the switch reverts to off and the error is
    // kept in gpuProbeError; the switch stays retryable (no more permanent
    // "GPU unavailable => disabled switch" dead end).
    const bool gpuPreferred =
        settings.value(QStringLiteral("search/gpuEnabled"), true).toBool();
    // QA/developer hooks that must be in effect before the first log line and
    // the initial GPU probe: WITCHFINDER_LOCALE / WITCHFINDER_LOG[_MODE].
    // main.cpp only re-applies them when the bridge could not adopt the value
    // (e.g. an invalid locale), so nothing is logged or applied twice (APP-19).
    const QString envLocale = qEnvironmentVariable("WITCHFINDER_LOCALE");
    const QString savedLocale = settings.value(QStringLiteral("ui/language")).toString();

    // Resolve the effective UI language BEFORE initLogging()/the startup log
    // (APP-03): WITCHFINDER_LOCALE (QA) > saved ui/language > the system locale
    // loaded by I18n::initialize() in main. A missing/corrupt catalog silently
    // keeps the previously active language.
    QString startupLocale;
    if (!envLocale.isEmpty() && I18n::availableLocales().contains(envLocale)) {
        startupLocale = envLocale;
    } else {
        startupLocale = savedLocale;
    }
    if (!startupLocale.isEmpty() && startupLocale != I18n::instance().currentLocale()) {
        if (!I18n::instance().load(startupLocale) && !envLocale.isEmpty() &&
            startupLocale == envLocale && !savedLocale.isEmpty() && savedLocale != startupLocale) {
            I18n::instance().load(savedLocale);
        }
    }
    if (!envLocale.isEmpty() && I18n::availableLocales().contains(envLocale) &&
        I18n::instance().currentLocale() == envLocale) {
        // Keep the historic WITCHFINDER_LOCALE behaviour: the QA override was
        // persisted through setLocale(), so a following (non-reset) run keeps
        // the chosen language.
        settings.setValue(QStringLiteral("ui/language"), envLocale);
    }

    // Load the optional diagnostic-log preference (and QA overrides) before
    // the first GPU probe so the startup/“GPU detection started” lines are
    // captured when logging is enabled.
    initLogging();
    LogBus::info(logUtf8(
        I18n::t("WitchFinder v%1 启动 · 界面语言 %2 · 逻辑核心 %3 · GPU 偏好 %4")
            .arg(QString::fromLatin1(kAppVersion))
            .arg(locale())
            .arg(hardwareThreads())
            .arg(gpuPreferred ? I18n::t("已开启") : I18n::t("已关闭"))));
    debugLog([this, envLocale, savedLocale]() {
        return I18n::t("界面语言解析：环境变量=%1 · 已保存=%2 · 生效=%3")
            .arg(envLocale.isEmpty() ? QStringLiteral("-") : envLocale)
            .arg(savedLocale.isEmpty() ? QStringLiteral("-") : savedLocale)
            .arg(locale());
    });
    gpuEnabled_ = gpuPreferred;
    gpuChecked_ = false;
    if (gpuPreferred) startGpuDetection();

    loadScope();
    total_ = countRegions(scopeBounds());
    coverage_ = QVariantMap{};
    {
        const VersionInfo* vi = findVersion(versionId_);
        const bool legacy = vi && vi->legacySpawn;
        coverage_ = defaultCoverageMap(resolveBedrockSpawnModel(vi, bedrockSimDistance_),
                                       versionLabel());
    }

    pollTimer_ = new QTimer(this);
    pollTimer_->setInterval(80);
    connect(pollTimer_, &QTimer::timeout, this, &QmlBridge::pollJob);

    monitor_ = std::make_unique<ResourceMonitor>();
    resourceTimer_ = new QTimer(this);
    resourceTimer_->setInterval(1000);
    connect(resourceTimer_, &QTimer::timeout, this, &QmlBridge::updateResourceUsage);
    resourceTimer_->start();
    updateResourceUsage();

    terminalWelcomeActive_ = true;
    refreshTerminalWelcome();
    if (logEnabled_) refreshLog(true);

    // Baseline for the centralised gpuChanged comparison: the QML bindings are
    // not connected yet, so no signal is needed here.
    lastGpuNotifyKey_ = gpuNotifyKey();
    lastGpuActive_ = gpuActive();
    lastGpuSelectable_ = gpuSelectable();
}

QmlBridge::~QmlBridge() {
    // Never block process exit on a cold OpenCL probe (APP-16): abandon its
    // result and detach a still-running worker. The worker owns only its
    // shared GpuProbeGate and never dereferences this object.
    abandonGpuProbe();
    if (gpuProbeThread_.joinable()) {
        const std::shared_ptr<GpuProbeGate> gate = gpuProbeGate_;
        QElapsedTimer grace;
        grace.start();
        while (gate && gate->running.load() && grace.elapsed() < 60) QThread::msleep(2);
        if (gate && gate->running.load()) gpuProbeThread_.detach();
        else gpuProbeThread_.join();
    }
    if (resourceThread_.joinable()) resourceThread_.join();
    if (pollTimer_) pollTimer_->stop();
    if (resourceTimer_) resourceTimer_->stop();
    if (logTimer_) logTimer_->stop();
    LogBus::shutdown();
    if (running_ || job_.isRunning()) {
        job_.requestCancel();
        job_.wait();
        running_ = false;
        cancelling_ = false;
    }
}

// ---------------------------------------------------------------------------
// Scope / versions / persistence
// ---------------------------------------------------------------------------

void QmlBridge::loadScope() {
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    platform_ = std::clamp(settings.value(QStringLiteral("search/platform"), 0).toInt(), 0, 1);

    versionIdJava_ = settings.value(QStringLiteral("ui/versionJava"), defaultVersionId(Platform::Java)).toInt();
    versionIdBedrock_ = settings.value(QStringLiteral("ui/versionBedrock"), defaultVersionId(Platform::Bedrock)).toInt();
    auto validFor = [](int id, Platform p) {
        const VersionInfo* v = findVersion(id);
        return v && v->platform == p;
    };
    if (!validFor(versionIdJava_, Platform::Java)) versionIdJava_ = defaultVersionId(Platform::Java);
    if (!validFor(versionIdBedrock_, Platform::Bedrock)) versionIdBedrock_ = defaultVersionId(Platform::Bedrock);
    versionId_ = platform_ == 0 ? versionIdJava_ : versionIdBedrock_;

    centerX_ = settings.value(QStringLiteral("search/centerX"), QStringLiteral("0")).toString();
    centerZ_ = settings.value(QStringLiteral("search/centerZ"), QStringLiteral("0")).toString();
    radius_ = settings
                  .value(platform_ == 0 ? QStringLiteral("search/radiusJava")
                                        : QStringLiteral("search/radiusBedrock"),
                         QStringLiteral("262144"))
                  .toString();
    bedrockSimDistance_ = std::clamp(
        settings.value(QStringLiteral("search/bedrockSimDistance"), kDefaultBedrockSimDistance).toInt(),
        kMinBedrockSimDistance, kMaxBedrockSimDistance);
    lowYMin_ = settings.value(QStringLiteral("search/lowYMin"), QStringLiteral("-64")).toString();
    lowYMax_ = settings.value(QStringLiteral("search/lowYMax"), QStringLiteral("-40")).toString();
    maxResults_ = settings.value(QStringLiteral("search/maxResults"), QStringLiteral("10")).toString();
    javaSearchMode_ = std::clamp(settings.value(QStringLiteral("search/javaSearchMode"), 0).toInt(), 0, 1);
    // B-001a workbench parameter: survives platform switches and is NOT reset
    // by resetPreferences(); unknown/corrupt saved values fall back to default.
    worldType_ = std::clamp(settings.value(QStringLiteral("search/worldType"), 0).toInt(), 0, 3);
    // One-time migration: earlier builds persisted the old default "500".
    // Existing users should get the new default 10 unless they choose otherwise.
    if (!settings.value(QStringLiteral("search/uxRound7Migrated"), false).toBool()) {
        if (maxResults_ == QStringLiteral("500")) maxResults_ = QStringLiteral("10");
        settings.setValue(QStringLiteral("search/uxRound7Migrated"), true);
    }

    // Repair corrupt/out-of-range saved scope instead of blocking startup.
    qint64 cx = 0, cz = 0, rad = 0;
    const bool parsed = parseCenterRadius(&cx, &cz, &rad);
    const bool inBorder = cx >= -kWorldBorder && cx <= kWorldBorder && cz >= -kWorldBorder &&
                          cz <= kWorldBorder;
    if (!parsed || !inBorder || !validRadiusForPlatform(radius_, platform_, &rad)) {
        centerX_ = QStringLiteral("0");
        centerZ_ = QStringLiteral("0");
        radius_ = QString::number(kDefaultRadius);
    }
    qint64 ymin = 0, ymax = 0, maxres = 0;
    if (!parseHumanInt(lowYMin_, ymin) || ymin < -64 || ymin > 320)
        lowYMin_ = QStringLiteral("-64");
    if (!parseHumanInt(lowYMax_, ymax) || ymax < -64 || ymax > 320)
        lowYMax_ = QStringLiteral("-40");
    if (!parseHumanInt(maxResults_, maxres) || maxres < 0 || maxres > 1000000)
        maxResults_ = QStringLiteral("10");
    if (parseHumanInt(lowYMin_, ymin) && parseHumanInt(lowYMax_, ymax) && ymin > ymax) {
        lowYMin_ = QStringLiteral("-64");
        lowYMax_ = QStringLiteral("-40");
    }
}

void QmlBridge::persistScope() {
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    settings.setValue(QStringLiteral("search/platform"), platform_);
    settings.setValue(QStringLiteral("search/centerX"), centerX_);
    settings.setValue(QStringLiteral("search/centerZ"), centerZ_);
    settings.setValue(platform_ == 0 ? QStringLiteral("search/radiusJava")
                                     : QStringLiteral("search/radiusBedrock"),
                      radius_);
    settings.setValue(QStringLiteral("search/bedrockSimDistance"), bedrockSimDistance_);
    settings.setValue(QStringLiteral("search/lowYMin"), lowYMin_);
    settings.setValue(QStringLiteral("search/lowYMax"), lowYMax_);
    settings.setValue(QStringLiteral("search/maxResults"), maxResults_);
    settings.setValue(QStringLiteral("search/javaSearchMode"), javaSearchMode_);
    settings.setValue(QStringLiteral("search/worldType"), worldType_);
    settings.setValue(QStringLiteral("ui/versionJava"), versionIdJava_);
    settings.setValue(QStringLiteral("ui/versionBedrock"), versionIdBedrock_);
}

bool QmlBridge::parseCenterRadius(qint64* cx, qint64* cz, qint64* rad) const {
    qint64 x = 0, z = 0, r = 0;
    if (!parseHumanInt(centerX_, x) || !parseHumanInt(centerZ_, z) || !parseHumanInt(radius_, r)) {
        return false;
    }
    if (r < 0) return false;
    if (cx) *cx = x;
    if (cz) *cz = z;
    if (rad) *rad = r;
    return true;
}

BlockBounds QmlBridge::scopeBounds() const {
    qint64 cx = 0, cz = 0, rad = 0;
    if (!parseCenterRadius(&cx, &cz, &rad)) return BlockBounds{};
    if (cx < -kWorldBorder || cx > kWorldBorder || cz < -kWorldBorder || cz > kWorldBorder) {
        return BlockBounds{};
    }
    SearchConfig c;
    c.platform = platform_ == 1 ? Platform::Bedrock : Platform::Java;
    c.centerX = cx;
    c.centerZ = cz;
    c.radius = rad;
    return effectiveSearchBounds(c);
}

void QmlBridge::setVersionId(int value) {
    if (running_ || cancelling_) return;
    const VersionInfo* info = findVersion(value);
    if (!info || info->platform != (platform_ == 1 ? Platform::Bedrock : Platform::Java)) return;
    if (versionId_ == value) return;
    versionId_ = value;
    if (platform_ == 0) versionIdJava_ = value;
    else versionIdBedrock_ = value;
    resetSession();
    persistScope();
    emit versionChanged();
    emit rangeChanged();
    emit bedrockSimDistanceChanged();
    emit stateChanged();
}

QVariantList QmlBridge::versionOptions() const {
    QVariantList out;
    for (const VersionInfo* v : versionsForPlatform(platform_ == 1 ? Platform::Bedrock : Platform::Java)) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), v->id);
        m.insert(QStringLiteral("label"), QString::fromUtf8(v->label));
        m.insert(QStringLiteral("approximate"), v->approximate);
        m.insert(QStringLiteral("legacySpawn"), v->legacySpawn);
        m.insert(QStringLiteral("exact"),
                 platform_ == 0 && javaNativeExactSupported(v->id));
        out.append(m);
    }
    return out;
}

// ---- GPU display names -----------------------------------------------------
// OpenCL on Windows returns architecture codes for AMD ("gfx1031"), which are
// not meaningful to most users.  Prefer the Windows display-adapter marketing
// name when available; otherwise map common gfx codes to a family label and
// keep the raw architecture code as secondary text (gpuArchitecture).
QString windowsAdapterNameFor(const QString& rawName, const QString& vendor) {
#ifdef Q_OS_WIN
    QSettings reg(QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}"),
                  QSettings::NativeFormat);
    const QStringList keys = reg.childGroups();
    const bool amd = rawName.startsWith(QStringLiteral("gfx"), Qt::CaseInsensitive) ||
                     vendor.contains(QStringLiteral("Advanced Micro Devices"), Qt::CaseInsensitive) ||
                     vendor.contains(QStringLiteral("AMD"), Qt::CaseInsensitive);
    const bool nvidia = vendor.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive);
    const bool intel = vendor.contains(QStringLiteral("Intel"), Qt::CaseInsensitive);
    QString fallback;
    for (const QString& key : keys) {
        reg.beginGroup(key);
        const QString desc = reg.value(QStringLiteral("DriverDesc")).toString().trimmed();
        const QString provider = reg.value(QStringLiteral("ProviderName")).toString().trimmed();
        reg.endGroup();
        if (desc.isEmpty()) continue;
        if (desc.contains(QStringLiteral("Microsoft Basic"), Qt::CaseInsensitive) ||
            provider.contains(QStringLiteral("GameViewer"), Qt::CaseInsensitive) ||
            provider.contains(QStringLiteral("Virtual"), Qt::CaseInsensitive)) {
            continue;
        }
        const bool amdDesc = desc.contains(QStringLiteral("Radeon"), Qt::CaseInsensitive) ||
                             desc.contains(QStringLiteral("AMD"), Qt::CaseInsensitive);
        const bool nvDesc = desc.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) ||
                            desc.contains(QStringLiteral("GeForce"), Qt::CaseInsensitive) ||
                            desc.contains(QStringLiteral("RTX"), Qt::CaseInsensitive);
        const bool intelDesc = desc.contains(QStringLiteral("Intel"), Qt::CaseInsensitive);
        if ((amd && amdDesc) || (nvidia && nvDesc) || (intel && intelDesc)) return desc;
        if (fallback.isEmpty()) fallback = desc;
    }
    return fallback;
#else
    Q_UNUSED(rawName);
    Q_UNUSED(vendor);
    return QString();
#endif
}

QString gpuArchitectureLabel(const QString& rawName) {
    const QString raw = rawName.trimmed();
    const QString key = raw.toLower();
    // `name` literals below contain a UTF-8 middle dot; fromUtf8 keeps it intact
    // (fromLatin1 produced "Â·" in the architecture label/log).
    auto family = [&](const char* name) { return raw + QStringLiteral(" · ") + QString::fromUtf8(name); };
    if (key == QStringLiteral("gfx1030")) return family("RDNA 2 · RX 6800/6900");
    if (key == QStringLiteral("gfx1031")) return family("RDNA 2 · RX 6700/6750");
    if (key == QStringLiteral("gfx1032")) return family("RDNA 2 · RX 6600");
    if (key == QStringLiteral("gfx1033") || key == QStringLiteral("gfx1034")) return family("RDNA 2 · RX 6400/6500");
    if (key == QStringLiteral("gfx1100")) return family("RDNA 3 · RX 7900");
    if (key == QStringLiteral("gfx1101")) return family("RDNA 3 · RX 7700/7800");
    if (key == QStringLiteral("gfx1102")) return family("RDNA 3 · RX 7600");
    if (key == QStringLiteral("gfx1200") || key == QStringLiteral("gfx1201")) return family("RDNA 4");
    if (key.startsWith(QStringLiteral("gfx10"))) return family("RDNA");
    if (key == QStringLiteral("gfx900") || key == QStringLiteral("gfx906")) return family("Vega / Radeon VII");
    if (key.startsWith(QStringLiteral("gfx9"))) return family("GCN / CDNA");
    return raw;
}

QString friendlyGpuName(const QString& rawName, const QString& vendor) {
    const QString raw = rawName.trimmed();
    if (raw.isEmpty()) return QStringLiteral("OpenCL GPU");
    // NVIDIA / Intel OpenCL names are already marketing strings.
    if (!raw.startsWith(QStringLiteral("gfx"), Qt::CaseInsensitive)) return raw;
    const QString adapter = windowsAdapterNameFor(raw, vendor);
    if (!adapter.isEmpty()) return adapter;
    const QString key = raw.toLower();
    if (key == QStringLiteral("gfx1031")) return QStringLiteral("AMD Radeon RX 6700/6750 系列");
    if (key == QStringLiteral("gfx1030")) return QStringLiteral("AMD Radeon RX 6800/6900 系列");
    if (key == QStringLiteral("gfx1032")) return QStringLiteral("AMD Radeon RX 6600 系列");
    if (key == QStringLiteral("gfx1033") || key == QStringLiteral("gfx1034")) return QStringLiteral("AMD Radeon RX 6400/6500 系列");
    if (key == QStringLiteral("gfx1100")) return QStringLiteral("AMD Radeon RX 7900 系列");
    if (key == QStringLiteral("gfx1101")) return QStringLiteral("AMD Radeon RX 7700/7800 系列");
    if (key == QStringLiteral("gfx1102")) return QStringLiteral("AMD Radeon RX 7600 系列");
    if (key == QStringLiteral("gfx1200") || key == QStringLiteral("gfx1201")) return QStringLiteral("AMD Radeon RX 9000 系列");
    if (key.startsWith(QStringLiteral("gfx"))) return QStringLiteral("AMD Radeon（%1）").arg(raw);
    return raw;
}

QString QmlBridge::versionLabel() const {
    const VersionInfo* info = findVersion(versionId_);
    return info ? QString::fromUtf8(info->label) : QStringLiteral("?");
}

bool QmlBridge::javaExact() const {
    return platform_ == 0 && javaNativeExactSupported(versionId_);
}

QString QmlBridge::javaPrecisionHint() const {
    if (platform_ != 0) return QString();
    if (javaNativeExactSupported(versionId_)) {
        return I18n::t("精确档：WitchFinder 原生精确引擎（支持 26.4–26.4.1、26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、1.20–1.20.6、1.19.3–1.19.4、1.19–1.19.2、1.18–1.18.2）");
    }
    return I18n::t("当前版本 %1 暂无原生精确引擎，仍用近似估算。")
        .arg(versionLabel());
}

int QmlBridge::threshold() const {
    qint64 ymax = 0;
    if (parseHumanInt(lowYMax_, ymax) && ymax >= -64 && ymax <= 320)
        return static_cast<int>(ymax);
    return defaultSearchConfig().lowYThreshold;
}

int QmlBridge::radiusMax() const {
    return radiusMaxForPlatform(platform_ == 1 ? Platform::Bedrock : Platform::Java);
}

bool QmlBridge::radiusClipped() const {
    qint64 cx = 0, cz = 0, rad = 0;
    if (!parseCenterRadius(&cx, &cz, &rad)) return false;
    if (cx < -kWorldBorder || cx > kWorldBorder || cz < -kWorldBorder || cz > kWorldBorder) return false;
    return cx - rad < -kWorldBorder || cx + rad > kWorldBorder || cz - rad < -kWorldBorder ||
           cz + rad > kWorldBorder;
}

QString QmlBridge::scopeSummary() const {
    qint64 cx = 0, cz = 0, rad = 0;
    if (!parseCenterRadius(&cx, &cz, &rad)) {
        return I18n::t("搜索范围参数无效");
    }
    const BlockBounds b = scopeBounds();
    if (!b.valid()) return I18n::t("搜索范围无效（请检查中心与半径）");
    return I18n::t("中心 (%1, %2) · 半径 %3 格 · %4 个区域")
        .arg(formatCount(cx))
        .arg(formatCount(cz))
        .arg(formatCount(rad))
        .arg(formatCount(countRegions(b)));
}

int QmlBridge::searchMinX() const { return scopeBounds().minX; }
int QmlBridge::searchMaxX() const { const BlockBounds b = scopeBounds(); return b.valid() ? b.maxX : 0; }
int QmlBridge::searchMinZ() const { return scopeBounds().minZ; }
int QmlBridge::searchMaxZ() const { const BlockBounds b = scopeBounds(); return b.valid() ? b.maxZ : 0; }
int QmlBridge::searchWidth() const { return static_cast<int>(scopeBounds().width()); }
int QmlBridge::searchHeight() const { return static_cast<int>(scopeBounds().height()); }

int QmlBridge::searchCenterX() const {
    qint64 cx = 0, cz = 0, rad = 0;
    return parseCenterRadius(&cx, &cz, &rad) ? static_cast<int>(std::clamp<qint64>(cx, -kWorldBorder, kWorldBorder)) : 0;
}

int QmlBridge::searchCenterZ() const {
    qint64 cx = 0, cz = 0, rad = 0;
    return parseCenterRadius(&cx, &cz, &rad) ? static_cast<int>(std::clamp<qint64>(cz, -kWorldBorder, kWorldBorder)) : 0;
}

int QmlBridge::regionMinX() const {
    const BlockBounds b = scopeBounds();
    if (!b.valid()) return 0;
    int minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    computeRegionBounds(b, minX, maxX, minZ, maxZ);
    return minX;
}

int QmlBridge::regionMaxX() const {
    const BlockBounds b = scopeBounds();
    if (!b.valid()) return 0;
    int minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    computeRegionBounds(b, minX, maxX, minZ, maxZ);
    return maxX;
}

int QmlBridge::regionMinZ() const {
    const BlockBounds b = scopeBounds();
    if (!b.valid()) return 0;
    int minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    computeRegionBounds(b, minX, maxX, minZ, maxZ);
    return minZ;
}

int QmlBridge::regionMaxZ() const {
    const BlockBounds b = scopeBounds();
    if (!b.valid()) return 0;
    int minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    computeRegionBounds(b, minX, maxX, minZ, maxZ);
    return maxZ;
}

qint64 QmlBridge::regionCount() const {
    return countRegions(scopeBounds());
}

int QmlBridge::blockExtent() const {
    const BlockBounds b = scopeBounds();
    return static_cast<int>(std::max(b.width(), b.height()));
}

int QmlBridge::gridColumns() const {
    const BlockBounds b = scopeBounds();
    if (!b.valid()) return 0;
    int minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    computeRegionBounds(b, minX, maxX, minZ, maxZ);
    return maxX - minX + 1;
}

int QmlBridge::hardwareThreads() const {
    return static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
}

int QmlBridge::threadCount() const {
    const int hw = hardwareThreads();
    if (threadSetting_ > 0) return std::clamp(threadSetting_, 1, hw);
    return autoThreadCount();
}

int QmlBridge::autoThreadCount() const {
    // Leave two logical cores for the Qt UI thread / compositor so animations
    // and input stay responsive while a CPU search is running.  The old auto
    // behaviour used every logical core, which could starve the interface.
    const int hw = hardwareThreads();
    if (hw <= 1) return 1;
    return std::max(1, hw - std::min(2, hw - 1));
}

void QmlBridge::setThreadSetting(int value) {
    if (running_ || cancelling_) return;
    value = std::clamp(value, 0, hardwareThreads());
    if (threadSetting_ == value) return;
    const int oldValue = threadSetting_;
    threadSetting_ = value;
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    settings.setValue(QStringLiteral("search/threadSetting"), threadSetting_);
    emit threadSettingChanged();
    emit stateChanged();
    logSettingChange("threadSetting", QString::number(oldValue), QString::number(value));
}

void QmlBridge::setSeed(const QString& value) {
    if (running_ || cancelling_) return;
    if (seed_ == value) return;
    seed_ = value;
    resetSession();
    const QString trimmed = seed_.trimmed();
    std::int64_t parsedProbe = 0;
    if (!trimmed.isEmpty() && !parseSeed(trimmed.toStdString(), parsedProbe)) {
        errorKind_ = QStringLiteral("invalidSeed");
    }
    emit seedChanged();
    emit stateChanged();
}

void QmlBridge::setPlatform(int value) {
    if (running_ || cancelling_) return;
    value = std::clamp(value, 0, 1);
    if (platform_ == value) return;
    const int oldPlatform = platform_;

    // Remember the outgoing platform's radius, then restore the incoming one.
    QString incomingRadius;
    {
        QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
        settings.setValue(oldPlatform == 0 ? QStringLiteral("search/radiusJava")
                                           : QStringLiteral("search/radiusBedrock"),
                          radius_);
        incomingRadius = settings
                             .value(value == 0 ? QStringLiteral("search/radiusJava")
                                               : QStringLiteral("search/radiusBedrock"),
                                    QStringLiteral("262144"))
                             .toString();
    }
    // APP-12: a radius saved for the other platform must still be legal for
    // the platform being switched to (own max, non-negative integer). Repair
    // it instead of carrying an invalid value into the new workbench, where it
    // would block start with no recovery path except retyping/restarting.
    if (!validRadiusForPlatform(incomingRadius, value)) {
        const QString rejected = incomingRadius;
        radius_ = QString::number(kDefaultRadius);
        debugLog([rejected]() {
            return I18n::t("切换平台：已保存的半径 %1 对目标平台无效，已回退默认 %2 格")
                .arg(rejected.isEmpty() ? QStringLiteral("<empty>") : rejected)
                .arg(kDefaultRadius);
        });
    } else {
        radius_ = incomingRadius;
    }
    platform_ = value;
    versionId_ = platform_ == 0 ? versionIdJava_ : versionIdBedrock_;
    if (platform_ == 1 && mode_ != 0) {
        mode_ = 0;
        emit modeChanged();
    }
    resetSession();
    persistScope();
    emit platformChanged();
    emit versionChanged();
    emit rangeChanged();
    emit bedrockSimDistanceChanged();
    emit stateChanged();
    refreshGpuChanged();
    logSettingChange("platform", QString::number(oldPlatform), QString::number(value));
}

void QmlBridge::setMode(int value) {
    if (running_ || cancelling_) return;
    if (platform_ == 1) value = 0;
    value = std::clamp(value, 0, 1);
    if (mode_ == value) return;
    const int oldMode = mode_;
    mode_ = value;
    resetSession();
    emit modeChanged();
    emit stateChanged();
    refreshGpuChanged();
    logSettingChange("mode", QString::number(oldMode), QString::number(value));
}

void QmlBridge::setCenterX(const QString& value) {
    if (running_ || cancelling_) return;
    if (centerX_ == value) return;
    const QString oldValue = centerX_;
    centerX_ = value;
    resetSession();
    persistScope();
    emit rangeChanged();
    emit stateChanged();
    logSettingChange("centerX", oldValue, value);
}

void QmlBridge::setCenterZ(const QString& value) {
    if (running_ || cancelling_) return;
    if (centerZ_ == value) return;
    const QString oldValue = centerZ_;
    centerZ_ = value;
    resetSession();
    persistScope();
    emit rangeChanged();
    emit stateChanged();
    logSettingChange("centerZ", oldValue, value);
}

void QmlBridge::setRadius(const QString& value) {
    if (running_ || cancelling_) return;
    if (radius_ == value) return;
    const QString oldValue = radius_;
    radius_ = value;
    resetSession();
    persistScope();
    emit rangeChanged();
    emit stateChanged();
    logSettingChange("radius", oldValue, value);
}

void QmlBridge::setLowYMin(const QString& value) {
    if (running_ || cancelling_) return;
    if (lowYMin_ == value) return;
    const QString oldValue = lowYMin_;
    lowYMin_ = value;
    resetSession();
    persistScope();
    emit rangeChanged();
    emit stateChanged();
    logSettingChange("lowYMin", oldValue, value);
}

void QmlBridge::setLowYMax(const QString& value) {
    if (running_ || cancelling_) return;
    if (lowYMax_ == value) return;
    const QString oldValue = lowYMax_;
    lowYMax_ = value;
    resetSession();
    persistScope();
    emit rangeChanged();
    emit stateChanged();
    logSettingChange("lowYMax", oldValue, value);
}

void QmlBridge::setMaxResults(const QString& value) {
    if (running_ || cancelling_) return;
    if (maxResults_ == value) return;
    const QString oldValue = maxResults_;
    maxResults_ = value;
    resetSession();
    persistScope();
    emit rangeChanged();
    emit stateChanged();
    logSettingChange("maxResults", oldValue, value);
}

void QmlBridge::setJavaSearchMode(int value) {
    if (running_ || cancelling_) return;
    if (platform_ == 1) value = 0;
    value = std::clamp(value, 0, 1);
    if (javaSearchMode_ == value) return;
    const int oldValue = javaSearchMode_;
    javaSearchMode_ = value;
    resetSession();
    persistScope();
    emit javaSearchModeChanged();
    emit rangeChanged();
    emit stateChanged();
    refreshGpuChanged();
    logSettingChange("javaSearchMode", QString::number(oldValue), QString::number(value));
}

void QmlBridge::setWorldType(int value) {
    if (running_ || cancelling_) return;
    // The world type drives both the biome map and the Java search config
    // (0 default, 1 large biomes, 2 single swamp, 3 amplified); single-swamp
    // restrictions are enforced by startBlockReason().
    value = std::clamp(value, 0, 3);
    if (worldType_ == value) return;
    const int oldValue = worldType_;
    worldType_ = value;
    resetSession();
    persistScope();
    emit worldTypeChanged();
    emit stateChanged();
    logSettingChange("worldType", QString::number(oldValue), QString::number(value));
}

double QmlBridge::exhaustiveEtaSeconds() const {
    if (platform_ != 0 || javaSearchMode_ != 1) return 0.0;
    // Empirical order: lossless gate263_precheck ≈ 0.81 ms/candidate plus
    // exact gate/HPos for precheck survivors ≈ 0.1 ms amortised, divided by
    // the measured ~3.5x parallel speedup of the native exhaustive path on
    // the default 6C/12T configuration.  This is an estimate for the UI only.
    return static_cast<double>(regionCount()) * 0.0009 / 3.5;
}

void QmlBridge::setBedrockSimDistance(int value) {
    if (running_ || cancelling_) return;
    value = std::clamp(value, kMinBedrockSimDistance, kMaxBedrockSimDistance);
    if (bedrockSimDistance_ == value) return;
    const int oldValue = bedrockSimDistance_;
    bedrockSimDistance_ = value;
    resetSession();
    persistScope();
    emit bedrockSimDistanceChanged();
    emit stateChanged();
    logSettingChange("bedrockSimDistance", QString::number(oldValue), QString::number(value));
}

QString QmlBridge::bedrockSpawnHint() const {
    const VersionInfo* info = findVersion(versionId_);
    const bool legacy = info ? info->legacySpawn : false;
    if (platform_ != 1) return QString();
    const BedrockSpawnModel m = resolveBedrockSpawnModel(info, bedrockSimDistance_);
    const int idx = info ? info->bedrockIndex : -1;
    if (legacy) {
        return I18n::t("旧版近似：24–54 格球壳（忽略模拟距离；历史半径证据有限）");
    }
    QString hint;
    if (m.simDistance <= 4) {
        hint = I18n::t("球壳 24–44 格（模拟距离 4）");
    } else {
        hint = I18n::t("球壳 24–128 格 · 模拟距离 %1 区块（区块 taxicab ≤ %2）")
                   .arg(m.simDistance)
                   .arg(m.chunkTaxicabLimit);
    }
    if (idx == 7) {
        hint += I18n::t(" · 1.16.100 前为近似");
    }
    if (idx >= 7 && idx <= 9 && m.simDistance >= 6) {
        hint += I18n::t(" · chunk 中心(+7) 距玩家 ≤96 格限制已建模");
    }
    if (idx == 10 && m.simDistance >= 6) {
        hint += I18n::t(" · 1.20.50 前 D≥6 的 96 格限制未建模");
    }
    return hint;
}

// ---------------------------------------------------------------------------
// Session / validation
// ---------------------------------------------------------------------------

QString QmlBridge::startBlockReason() const {
    if (running_ || cancelling_) return QStringLiteral("running");
    const Platform platform = platform_ == 1 ? Platform::Bedrock : Platform::Java;
    const VersionInfo* info = findVersion(versionId_);
    if (!info || info->platform != platform) return QStringLiteral("invalidVersion");

    const QString trimmed = seed_.trimmed();
    if (trimmed.isEmpty()) return QStringLiteral("emptySeed");
    std::int64_t parsed = 0;
    if (!parseSeed(trimmed.toStdString(), parsed)) return QStringLiteral("invalidSeed");

    qint64 cx = 0, cz = 0, rad = 0;
    if (!parseHumanInt(centerX_, cx) || !parseHumanInt(centerZ_, cz)) {
        return QStringLiteral("invalidCenter");
    }
    if (cx < -kWorldBorder || cx > kWorldBorder || cz < -kWorldBorder || cz > kWorldBorder) {
        return QStringLiteral("centerOutOfRange");
    }
    if (!parseHumanInt(radius_, rad) || rad < 0) return QStringLiteral("invalidRadius");
    if (rad > radiusMax()) return QStringLiteral("radiusTooLarge");

    SearchConfig c;
    c.platform = platform;
    c.centerX = cx;
    c.centerZ = cz;
    c.radius = rad;
    if (!effectiveSearchBounds(c).valid()) return QStringLiteral("emptyScope");
    if (platform == Platform::Java) {
        qint64 ymin = 0, ymax = 0, maxres = 0;
        if (!parseHumanInt(lowYMin_, ymin) || ymin < -64 || ymin > 320)
            return QStringLiteral("invalidLowYMin");
        if (!parseHumanInt(lowYMax_, ymax) || ymax < -64 || ymax > 320)
            return QStringLiteral("invalidLowYMax");
        if (ymin > ymax) return QStringLiteral("lowYRange");
        if (!parseHumanInt(maxResults_, maxres) || maxres < 0 || maxres > 1000000)
            return QStringLiteral("invalidMaxResults");
        if (javaSearchMode_ != 0 && javaSearchMode_ != 1)
            return QStringLiteral("invalidSearchMode");
        // B-001b: single-biome swamp enumerates every candidate, so it needs
        // the GPU fast tier.  Exhaustive is always rejected (enabling the GPU
        // would not make it a GPU run), hence FastOnly is checked first.
        if (worldType_ == 2 && javaSearchMode_ != 0)
            return QStringLiteral("singleSwampFastOnly");
        if (worldType_ == 2 && !gpuEnabled_)
            return QStringLiteral("singleSwampNeedsGpu");
        if (gpuProbing_ && gpuEnabled_) return QStringLiteral("gpuProbing");
        if (gpuEnabled_ && !gpuAvailable_) return QStringLiteral("gpuUnavailable");
        // Only an actually active GPU fast search is restricted by Y>0 range
        // size.  Complete exhaustive mode is CPU-only and only warns (no
        // refusal, no ack gate); GPU is simply kept out of that run.
        const std::int64_t genericRegionCap =
            worldType_ == 3 ? kGpuGenericMaxRegionsAmplified : kGpuGenericMaxRegions;
        if (gpuActive() && ymax > 0 && regionCount() > genericRegionCap)
            return QStringLiteral("gpuUnsupportedY");
    }
    return QString();
}

bool QmlBridge::canStart() const {
    return startBlockReason().isEmpty() && !running_;
}

SearchConfig QmlBridge::buildConfig(bool* ok) const {
    if (ok) *ok = false;
    SearchConfig c = defaultSearchConfig();
    c.platform = platform_ == 1 ? Platform::Bedrock : Platform::Java;
    c.versionId = versionId_;
    std::int64_t parsedSeed = 0;
    if (!parseSeed(seed_.trimmed().toStdString(), parsedSeed)) return c;
    qint64 cx = 0, cz = 0, rad = 0;
    if (!parseCenterRadius(&cx, &cz, &rad)) return c;
    c.seed = parsedSeed;
    c.centerX = cx;
    c.centerZ = cz;
    c.radius = rad;
    c.bedrockSimDistance = bedrockSimDistance_;
    c.threads = threadCount();
    if (c.platform == Platform::Java) {
        qint64 ymin = 0, ymax = 0, maxres = 0;
        if (parseHumanInt(lowYMin_, ymin)) c.lowYMin = static_cast<int>(ymin);
        if (parseHumanInt(lowYMax_, ymax)) c.lowYThreshold = static_cast<int>(ymax);
        if (parseHumanInt(maxResults_, maxres)) c.maxResults = static_cast<int>(maxres);
        c.javaSearchMode = javaSearchMode_;
        // B-001b: non-default world types are honoured by the Java search
        // gate (large climate/terrain; single-swamp candidates + GPU fast).
        // Bedrock stays on the default world (only set inside the Java branch).
        c.worldType = worldGenTypeFromInt(worldType_);
        // Exhaustive mode is CPU-only and only warns; keep the GPU preference
        // in config (the core routes exhaustive to CPU regardless), while
        // searchUsesGpu_ below records that this particular run is CPU.
        c.gpuAccel = gpuEnabled_;
    }
    std::string reason;
    if (!validateSearchConfig(c, &reason)) return c;
    const VersionInfo* info = findVersion(c.versionId);
    if (!info || info->platform != c.platform) return c;
    if (ok) *ok = true;
    return c;
}

void QmlBridge::resetSession() {
    hits_.clear();
    coverage_.clear();
    progress_ = 0.0;
    processed_ = 0;
    liveHits_ = 0;
    elapsed_ = 0.0;
    total_ = countRegions(scopeBounds());
    phase_ = QStringLiteral("idle");
    errorKind_.clear();
    lastLogMilestone_ = -1;
    lastCoveragePhase_ = false;
    lastSearchedSeed_.clear();
    searchUsesGpu_ = false;
    const VersionInfo* vi = findVersion(versionId_);
    const BedrockSpawnModel model = resolveBedrockSpawnModel(vi, bedrockSimDistance_);
    coverage_ = defaultCoverageMap(model, versionLabel());
    emit hitsChanged();
    emit coverageChanged();
    emit progressChanged();
    // Any parameter change may alter gpuActive/gpuSelectable (platform, Java
    // search tier, mode, ...); the central comparison emits gpuChanged exactly
    // once when something notified by it actually changed (APP-01).
    refreshGpuChanged();
}

void QmlBridge::setErrorKind(const QString& kind) {
    if (errorKind_ == kind) return;
    errorKind_ = kind;
    emit stateChanged();
}

void QmlBridge::appendProgressLog(const QString& line) {
    if (!progressLog_.isEmpty()) progressLog_ += QLatin1Char('\n');
    progressLog_ += line;
    emit progressLogChanged();
}

// Flat chronological feedback list (oldest first), modelled on SlimeFinder's
// FeedbackPanel: error / warning / info only, warnings and errors counted for
// the activity-dock badge, successful events deliberately excluded (progress
// and the log tab already cover those).  The oldest entries are dropped past
// a hard cap; counts always describe the entries still shown.
void QmlBridge::addFeedback(int level, const QString& message) {
    level = std::clamp(level, 0, 2);
    QVariantMap entry;
    entry.insert(QStringLiteral("level"), level);
    entry.insert(QStringLiteral("time"), QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
    entry.insert(QStringLiteral("message"), message);
    const QString tag = level == 0 ? I18n::t("错误") : (level == 1 ? I18n::t("警告") : I18n::t("信息"));
    const QString line = entry.value(QStringLiteral("time")).toString() + QStringLiteral(" [") + tag +
                         QStringLiteral("] ") + message;
    feedbackEntries_.append(entry);
    feedbackLogLines_.append(line);
    if (!feedbackLog_.isEmpty()) feedbackLog_ += QLatin1Char('\n');
    feedbackLog_ += line;
    // APP-14: trim the oldest entry AND its formatted line together so the
    // "copy all" text always equals the list contents (and both are bounded by
    // the same constant). Removing the known prefix is O(1) amortised; the
    // rebuild is only a safety net should the text ever have diverged.
    while (feedbackEntries_.size() > kFeedbackMaxEntries) {
        const int oldLevel = feedbackEntries_.takeAt(0).toMap().value(QStringLiteral("level")).toInt();
        if (oldLevel == 1) --feedbackWarningCount_;
        else if (oldLevel == 0) --feedbackErrorCount_;
        const QString dropped = feedbackLogLines_.takeFirst();
        if (feedbackLog_.startsWith(dropped)) {
            feedbackLog_.remove(0, dropped.size());
            if (feedbackLog_.startsWith(QLatin1Char('\n'))) feedbackLog_.remove(0, 1);
        } else {
            feedbackLog_ = feedbackLogLines_.join(QLatin1Char('\n'));
        }
    }
    if (level == 1) ++feedbackWarningCount_;
    else if (level == 0) ++feedbackErrorCount_;
    emit feedbackLogChanged();
}

QString QmlBridge::startBlockMessage(const QString& block) const {
    if (block == QStringLiteral("emptySeed") || block == QStringLiteral("invalidSeed"))
        return I18n::t("无法开始：请先填写有效的世界种子。");
    if (block == QStringLiteral("invalidCenter"))
        return I18n::t("无法开始：中心坐标不是有效整数。");
    if (block == QStringLiteral("centerOutOfRange"))
        return I18n::t("无法开始：中心超出世界边界。");
    if (block == QStringLiteral("invalidRadius"))
        return I18n::t("无法开始：半径不是有效的非负整数。");
    if (block == QStringLiteral("radiusTooLarge"))
        return I18n::t("无法开始：半径超过当前平台上限。");
    if (block == QStringLiteral("invalidVersion"))
        return I18n::t("无法开始：当前版本无效。");
    if (block == QStringLiteral("gpuProbing"))
        return I18n::t("无法开始：正在检测 GPU，请稍候。");
    if (block == QStringLiteral("gpuUnavailable"))
        return I18n::t("无法开始：GPU 不可用，请关闭 GPU 加速或修复 OpenCL 环境。");
    if (block == QStringLiteral("gpuUnsupportedY"))
        return I18n::t("无法开始：GPU 在 Y 上限 > 0 时仅支持小范围；请缩小范围、调整 Y 上限或关闭 GPU。");
    if (block == QStringLiteral("singleSwampFastOnly"))
        return I18n::t("单群系·沼泽搜索请使用原生精准档（GPU）；完全穷举档不支持。");
    if (block == QStringLiteral("singleSwampNeedsGpu"))
        return I18n::t("单群系·沼泽搜索需开启 GPU 加速（候选极多，CPU 不适用）。");
    return I18n::t("无法开始：当前搜索范围无效。");
}

void QmlBridge::initLogging() {
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    logEnabled_ = settings.value(QStringLiteral("logging/enabled"), false).toBool();
    logMode_ = settings.value(QStringLiteral("logging/mode"), QStringLiteral("brief")).toString() ==
                       QStringLiteral("detailed")
                   ? 1
                   : 0;
    // Early QA hooks (APP-19): applied here, i.e. before the startup log line
    // and the initial GPU probe, so WITCHFINDER_LOG=1 captures both. The
    // previous setLogMode()/setLogEnabled() behaviour (persisting the chosen
    // value) is preserved; main.cpp only retries when it did not stick.
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOG_MODE")) {
        logMode_ = qEnvironmentVariable("WITCHFINDER_LOG_MODE") == QStringLiteral("detailed") ? 1 : 0;
        settings.setValue(QStringLiteral("logging/mode"),
                          logMode_ == 1 ? QStringLiteral("detailed") : QStringLiteral("brief"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOG")) {
        logEnabled_ = qEnvironmentVariableIntValue("WITCHFINDER_LOG") != 0;
        settings.setValue(QStringLiteral("logging/enabled"), logEnabled_);
    }
    logFilter_ = 0;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                        QStringLiteral("/logs");
    const bool ok = LogBus::init(std::filesystem::path(dir.toStdWString()));
    logTimer_ = new QTimer(this);
    logTimer_->setInterval(500);
    connect(logTimer_, &QTimer::timeout, this, [this]() { refreshLog(false); });
    logError_ = ok ? QString() : QString::fromStdString(LogBus::lastError());
    if (!ok) logEnabled_ = false;
    if (logEnabled_ && !applyLogMode()) {
        logEnabled_ = false;
        settings.setValue(QStringLiteral("logging/enabled"), false);
    }
    if (logEnabled_) logTimer_->start();
}

bool QmlBridge::applyLogMode() {
    const LogMode target = logMode_ == 1 ? LogMode::Detailed : LogMode::Brief;
    const bool ok = LogBus::setMode(logEnabled_ ? target : LogMode::Off);
    logError_ = QString::fromStdString(LogBus::lastError());
    logFile_ = QString::fromStdWString(LogBus::currentFile());
    return ok;
}

void QmlBridge::refreshLog(bool force) {
    if (!logEnabled_) {
        const bool hadText = !logText_.isEmpty();
        logText_.clear();
        logCount_ = 0;
        logDropped_ = 0;
        logFile_ = QString::fromStdWString(LogBus::currentFile());
        logError_ = QString::fromStdString(LogBus::lastError());
        if (hadText) emit logTextChanged();
        if (force) emit logChanged();
        return;
    }
    const std::uint64_t rev = LogBus::revision();
    if (!force && rev == logRevision_) return;
    logRevision_ = rev;
    const std::vector<LogEntry> entries = LogBus::snapshot();
    QStringList lines;
    lines.reserve(static_cast<int>(entries.size()));
    for (const LogEntry& e : entries) {
        const int lv = static_cast<int>(e.level);
        const bool pass = logFilter_ == 0 || (logFilter_ == 1 && lv >= static_cast<int>(LogLevel::Info)) ||
                          (logFilter_ == 2 && lv >= static_cast<int>(LogLevel::Warning)) ||
                          (logFilter_ == 3 && lv >= static_cast<int>(LogLevel::Error));
        if (!pass) continue;
        lines << QString::fromStdString(e.time) + QStringLiteral(" [") +
                     QString::fromLatin1(LogBus::levelName(e.level)) + QStringLiteral("] ") +
                     QString::fromStdString(e.text);
    }
    const QString text = lines.join(QLatin1Char('\n'));
    const bool textChanged = text != logText_;
    logText_ = text;
    logCount_ = static_cast<int>(entries.size());
    logDropped_ = static_cast<int>(LogBus::droppedCount());
    logFile_ = QString::fromStdWString(LogBus::currentFile());
    logError_ = QString::fromStdString(LogBus::lastError());
    if (textChanged) emit logTextChanged();
    emit logChanged();
}

void QmlBridge::setLogEnabled(bool value) {
    if (value == logEnabled_) return;
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    if (!value) {
        if (logEnabled_) {
            LogBus::info(logUtf8(I18n::t("日志已关闭")));
            LogBus::setMode(LogMode::Off);
        }
        logEnabled_ = false;
        settings.setValue(QStringLiteral("logging/enabled"), false);
        if (logTimer_) logTimer_->stop();
        logError_ = QString::fromStdString(LogBus::lastError());
        refreshLog(true);
        emit logChanged();
        return;
    }
    logEnabled_ = true;
    if (!applyLogMode()) {
        logEnabled_ = false;
        settings.setValue(QStringLiteral("logging/enabled"), false);
        logError_ = QString::fromStdString(LogBus::lastError());
        refreshLog(true);
        emit logChanged();
        addFeedback(0, I18n::t("日志启用失败：%1").arg(logError_));
        return;
    }
    settings.setValue(QStringLiteral("logging/enabled"), true);
    if (logTimer_) logTimer_->start();
    LogBus::info(logUtf8(I18n::t("日志已启用（%1）").arg(logMode_ == 1 ? I18n::t("详细") : I18n::t("简要"))));
    refreshLog(true);
    emit logChanged();
}

void QmlBridge::setLogMode(int value) {
    value = std::clamp(value, 0, 1);
    logMode_ = value;
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    settings.setValue(QStringLiteral("logging/mode"),
                      value == 1 ? QStringLiteral("detailed") : QStringLiteral("brief"));
    if (logEnabled_) {
        if (applyLogMode()) {
            LogBus::info(logUtf8(I18n::t("日志级别切换为%1").arg(value == 1 ? I18n::t("详细") : I18n::t("简要"))));
        } else {
            logEnabled_ = false;
            settings.setValue(QStringLiteral("logging/enabled"), false);
            if (logTimer_) logTimer_->stop();
            addFeedback(0, I18n::t("日志启用失败：%1").arg(logError_));
        }
    }
    refreshLog(true);
    emit logChanged();
}

void QmlBridge::setLogFilter(int value) {
    value = std::clamp(value, 0, 3);
    if (logFilter_ == value) return;
    logFilter_ = value;
    refreshLog(true);
    emit logChanged();
}

void QmlBridge::clearFeedback() {
    feedbackEntries_.clear();
    feedbackLog_.clear();
    feedbackLogLines_.clear();
    feedbackWarningCount_ = 0;
    feedbackErrorCount_ = 0;
    emit feedbackLogChanged();
}

void QmlBridge::clearLog() {
    LogBus::clear();
    refreshLog(true);
    emit logChanged();
}

void QmlBridge::openLogFolder() {
    const QString dir = QString::fromStdWString(LogBus::directory());
    if (dir.isEmpty()) return;
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

bool QmlBridge::running() const { return running_; }
bool QmlBridge::cancelling() const { return cancelling_; }

void QmlBridge::start() {
    if (running_ || cancelling_) return;
    const QString block = startBlockReason();
    if (!block.isEmpty()) {
        if (block == QStringLiteral("emptySeed") || block == QStringLiteral("invalidSeed")) {
            setErrorKind(QStringLiteral("invalidSeed"));
        }
        const int level = (block == QStringLiteral("gpuUnavailable") ||
                           block == QStringLiteral("invalidVersion")) ? 0 : 1;
        const QString message = startBlockMessage(block);
        addFeedback(level, message);
        LogBus::warning(logUtf8(message));
        return;
    }
    bool ok = false;
    const SearchConfig config = buildConfig(&ok);
    if (!ok) {
        setErrorKind(QStringLiteral("internal"));
        addFeedback(0, I18n::t("搜索失败：内部错误。"));
        LogBus::error(logUtf8(I18n::t("搜索启动失败：内部错误。")));
        return;
    }

    resetSession();
    lastSearchedSeed_ = seed_.trimmed();
    running_ = true;
    cancelling_ = false;
    phase_ = QStringLiteral("running");
    errorKind_.clear();
    clock_.start();
    elapsed_ = 0.0;
    progress_ = 0.0;
    processed_ = 0;
    liveHits_ = 0;
    total_ = countRegions(effectiveSearchBounds(config));
    hits_.clear();
    // Exhaustive mode is CPU-only.  A retained GPU preference is NOT a GPU
    // run for this session (and must not look like a GPU->CPU fallback).
    const bool exhaustiveRun = config.platform == Platform::Java && config.javaSearchMode == 1;
    searchUsesGpu_ = config.gpuAccel && !exhaustiveRun;
    refreshGpuChanged();

    const VersionInfo* info = findVersion(config.versionId);
    const bool bedrock = config.platform == Platform::Bedrock;
    const QString modeText = searchUsesGpu_ ? QStringLiteral("GPU")
                             : (exhaustiveRun ? I18n::t("完全穷举档") : QStringLiteral("CPU"));
    addFeedback(2, I18n::t("开始搜索 · %1 · 半径 %2 格 · %3")
                       .arg(versionLabel())
                       .arg(formatCount(config.radius))
                       .arg(modeText));
    LogBus::info(logUtf8(
        I18n::t("搜索参数：种子 %1 · 平台 %2 · 版本 %3 · 中心 (%4, %5) · 半径 %6 格 · 模式 %7 · 线程 %8")
            .arg(QString::number(static_cast<long long>(config.seed)))
            .arg(bedrock ? QStringLiteral("Bedrock") : QStringLiteral("Java"))
            .arg(versionLabel())
            .arg(formatCount(config.centerX))
            .arg(formatCount(config.centerZ))
            .arg(formatCount(config.radius))
            .arg(modeText)
            .arg(config.threads)));
    debugLog([this, config, exhaustiveRun, bedrock]() {
        return I18n::t("搜索调度：worker 线程 %1（硬件 %2 · 线程设置 %3） · 区域 %4 · 半径 %5 格 · 平台 %6 · 穷举=%7")
            .arg(config.threads)
            .arg(hardwareThreads())
            .arg(threadSetting_)
            .arg(formatCount(regionCount()))
            .arg(formatCount(config.radius))
            .arg(bedrock ? QStringLiteral("Bedrock") : QStringLiteral("Java"))
            .arg(exhaustiveRun ? QStringLiteral("true") : QStringLiteral("false"));
    });
    if (bedrock) {
        const BedrockSpawnModel model = resolveBedrockSpawnModel(info, config.bedrockSimDistance);
        appendProgressLog(
            I18n::t("开始搜索：种子 %1 · Minecraft Bedrock %2 · 中心 (%3, %4) · 半径 %5 格 · 球壳 %6–%7 格 · 模拟距离 %8")
                .arg(QString::number(static_cast<long long>(config.seed)))
                .arg(versionLabel())
                .arg(formatCount(config.centerX))
                .arg(formatCount(config.centerZ))
                .arg(formatCount(config.radius))
                .arg(model.innerRadius)
                .arg(model.outerRadius)
                .arg(model.legacySpawn ? I18n::t("不生效") : QString::number(model.simDistance)));
        if (info && info->approximate) {
            const QString note = I18n::t("注意：0.14–0.16 为早期版本组，群系与生成按 1.0 上游近似。");
            appendProgressLog(note);
            addFeedback(1, note);
            LogBus::warning(logUtf8(note));
        }
    } else {
        if (javaNativeExactSupported(config.versionId)) {
            const QString modeText = config.javaSearchMode == 1 ? I18n::t("完全穷举档")
                                                                 : I18n::t("原生精准档");
            const QString maxText = config.maxResults > 0 ? QString::number(config.maxResults)
                                                           : I18n::t("不限");
            appendProgressLog(
                I18n::t("开始搜索：种子 %1 · Minecraft Java %2 · 普通世界 · 中心 (%3, %4) · 半径 %5 格 · 原生精确档 · 精确 Y ≤ %6 · Y ≥ %7 · %8 · 最多显示 %9 条")
                    .arg(QString::number(static_cast<long long>(config.seed)))
                    .arg(versionLabel())
                    .arg(formatCount(config.centerX))
                    .arg(formatCount(config.centerZ))
                    .arg(formatCount(config.radius))
                    .arg(config.lowYThreshold)
                    .arg(config.lowYMin)
                    .arg(modeText)
                    .arg(maxText));
        } else {
            appendProgressLog(
                I18n::t("开始搜索：种子 %1 · Minecraft Java %2 · 普通世界 · 中心 (%3, %4) · 半径 %5 格 · 估算 Y ≤ %6")
                    .arg(QString::number(static_cast<long long>(config.seed)))
                    .arg(versionLabel())
                    .arg(formatCount(config.centerX))
                    .arg(formatCount(config.centerZ))
                    .arg(formatCount(config.radius))
                    .arg(config.lowYThreshold));
        }
    }

    if (exhaustiveRun && config.gpuAccel) {
        const QString note =
            I18n::t("提示：完全穷举档仅使用 CPU；已开启的 GPU 不参与本次搜索（只提醒，不阻止开始）。");
        appendProgressLog(note);
        addFeedback(1, note);
        LogBus::warning(logUtf8(I18n::t("GPU 已开启但完全穷举档仅使用 CPU")));
    }

    if (!job_.start(config)) {
        running_ = false;
        phase_ = QStringLiteral("failed");
        errorKind_ = QStringLiteral("internal");
        appendProgressLog(I18n::t("搜索失败：内部错误。"));
        addFeedback(0, I18n::t("搜索失败：内部错误。"));
        LogBus::error(logUtf8(I18n::t("搜索启动失败：内部错误。")));
        emit progressChanged();
        emit stateChanged();
        return;
    }
    pollTimer_->start();
    emit coverageChanged();
    emit hitsChanged();
    emit progressChanged();
    emit stateChanged();
}

void QmlBridge::cancel() {
    if (!running_ || cancelling_) return;
    cancelling_ = true;
    phase_ = QStringLiteral("cancelling");
    job_.requestCancel();
    appendProgressLog(I18n::t("正在停止搜索…"));
    LogBus::info(logUtf8(I18n::t("收到取消请求")));
    emit stateChanged();
}

QVariantMap QmlBridge::coverageToVariant(const BedrockCoverage& c) const {
    const VersionInfo* info = findVersion(versionId_);
    const BedrockSpawnModel model = resolveBedrockSpawnModel(info, bedrockSimDistance_);
    QVariantMap m = defaultCoverageMap(model, versionLabel(), c.totalHuts);
    if (c.valid || c.totalHuts > 0) {
        m.insert(QStringLiteral("valid"), c.valid && c.count > 0);
        m.insert(QStringLiteral("count"), c.count);
        m.insert(QStringLiteral("centerX"), c.centerX);
        m.insert(QStringLiteral("centerZ"), c.centerZ);
        m.insert(QStringLiteral("totalHuts"), c.totalHuts);
        if (c.outerRadius > 0) m.insert(QStringLiteral("outerRadius"), c.outerRadius);
        if (c.innerRadius > 0) m.insert(QStringLiteral("innerRadius"), c.innerRadius);
        if (c.chunkTaxicabLimit > 0) m.insert(QStringLiteral("chunkLimit"), c.chunkTaxicabLimit);
        m.insert(QStringLiteral("simDistance"), c.simDistance);
        m.insert(QStringLiteral("legacySpawn"), c.legacySpawn);
    }
    QVariantList huts;
    if (c.valid) {
        huts.reserve(static_cast<int>(c.huts.size()));
        for (const BedrockHut& h : c.huts) {
            QVariantMap hm;
            hm.insert(QStringLiteral("x"), h.x);
            hm.insert(QStringLiteral("z"), h.z);
            const long long dx = static_cast<long long>(h.x) - c.centerX;
            const long long dz = static_cast<long long>(h.z) - c.centerZ;
            hm.insert(QStringLiteral("dist"), static_cast<int>(std::llround(std::hypot(static_cast<double>(dx), static_cast<double>(dz)))));
            huts.append(hm);
        }
    }
    m.insert(QStringLiteral("huts"), huts);
    return m;
}

void QmlBridge::pollJob() {
    if (!running_) return;

    if (!job_.isFinished()) {
        const SearchProgress p = job_.progress();
        processed_ = p.processedRegions;
        if (p.totalRegions > 0) total_ = p.totalRegions;
        liveHits_ = p.hits;
        progress_ = total_ > 0
                        ? std::clamp(static_cast<double>(processed_) / static_cast<double>(total_), 0.0, 1.0)
                        : 0.0;
        elapsed_ = clock_.isValid() ? static_cast<double>(clock_.elapsed()) / 1000.0 : 0.0;

        if (p.coveragePhase && platform_ == 1) {
            progress_ = 1.0;
            if (!lastCoveragePhase_) {
                lastCoveragePhase_ = true;
                phase_ = QStringLiteral("coverage");
                appendProgressLog(
                    I18n::t("区域扫描完成：找到 %1 座沼泽小屋 · 正在计算覆盖最多的小屋组合…")
                        .arg(p.hits));
                emit stateChanged();
            }
        }
        const int pct = static_cast<int>(progress_ * 100.0);
        for (const int milestone : {25, 50, 75}) {
            if (pct >= milestone && lastLogMilestone_ < milestone) {
                lastLogMilestone_ = milestone;
                if (platform_ == 1) {
                    appendProgressLog(
                        I18n::t("进度 %1% · 已扫描 %2 / %3 个区域 · 已找到小屋 %4 座")
                            .arg(pct)
                            .arg(formatCount(processed_))
                            .arg(formatCount(total_))
                            .arg(liveHits_));
                } else {
                    appendProgressLog(
                        I18n::t("进度 %1% · 已扫描 %2 / %3 个区域 · 命中 %4")
                            .arg(pct)
                            .arg(formatCount(processed_))
                            .arg(formatCount(total_))
                            .arg(liveHits_));
                }
                debugLog([this, pct]() {
                    return I18n::t("进度里程碑：%1% · 已扫描 %2 / %3 个区域 · 命中 %4 · 用时 %5 s")
                        .arg(pct)
                        .arg(formatCount(processed_))
                        .arg(formatCount(total_))
                        .arg(liveHits_)
                        .arg(QString::number(elapsed_, 'f', 2));
                });
            }
        }
        emit progressChanged();
        return;
    }

    pollTimer_->stop();
    job_.wait();
    const SearchOutcome outcome = job_.takeOutcome();
    running_ = false;
    cancelling_ = false;
    processed_ = outcome.progress.processedRegions;
    if (outcome.progress.totalRegions > 0) total_ = outcome.progress.totalRegions;
    liveHits_ = outcome.progress.hits;
    elapsed_ = outcome.elapsedSeconds >= 0.0 && outcome.elapsedSeconds > 0.0
                   ? outcome.elapsedSeconds
                   : (clock_.isValid() ? static_cast<double>(clock_.elapsed()) / 1000.0 : 0.0);
    progress_ = (total_ > 0 && !outcome.cancelled && outcome.error == SearchError::None &&
                 outcome.progress.completed)
                    ? 1.0
                    : (total_ > 0 ? std::clamp(static_cast<double>(processed_) / static_cast<double>(total_), 0.0, 1.0) : 0.0);
    lastCoveragePhase_ = false;
    // Hard GPU contract: searchUsesGpu_ is the mode selected before start and
    // is never flipped to CPU during/after the run.  A mismatch between the
    // requested mode and outcome.usedGpu is a failed GPU run, not a fallback.
    const bool gpuRun = outcome.config.gpuAccel && outcome.config.javaSearchMode == 0;
    const bool gpuContractBroken = gpuRun && outcome.error == SearchError::None &&
                                   !outcome.cancelled && !outcome.usedGpu;

    hits_.clear();
    QVariantMap newCoverage;
    const VersionInfo* info = findVersion(versionId_);
    const bool bedrock = platform_ == 1;
    if (!bedrock && outcome.error == SearchError::None) {
        if (outcome.usedGpu) {
            appendProgressLog(I18n::t("加速后端：OpenCL GPU 全程搜索（预筛 + 收尾）"));
        } else if (outcome.config.javaSearchMode == 1) {
            appendProgressLog(I18n::t("加速后端：CPU 多线程（完全穷举档；GPU 不参与）"));
        }
    }
    if (bedrock) {
        newCoverage = coverageToVariant(outcome.coverage);
    } else {
        hits_.reserve(static_cast<int>(outcome.hits.size()));
        int rank = 1;
        for (const SearchHit& h : outcome.hits) {
            QVariantMap item;
            item.insert(QStringLiteral("rank"), rank++);
            item.insert(QStringLiteral("approxY"), h.approxY);
            item.insert(QStringLiteral("x"), h.x);
            item.insert(QStringLiteral("z"), h.z);
            item.insert(QStringLiteral("earlyRiskFlags"), static_cast<uint>(h.earlyRiskFlags));
            item.insert(QStringLiteral("hposRisk"), h.hposRisk);
            item.insert(QStringLiteral("tp"), QString::fromStdString(tpCommand(h)));
            const double dist = std::hypot(static_cast<double>(h.x) - outcome.config.centerX,
                                           static_cast<double>(h.z) - outcome.config.centerZ);
            item.insert(QStringLiteral("distance"), static_cast<int>(std::lround(dist)));
            hits_.append(item);
        }
    }

    if (outcome.error != SearchError::None || gpuContractBroken) {
        phase_ = QStringLiteral("failed");
        if (gpuRun || outcome.error == SearchError::GpuUnavailable ||
            outcome.error == SearchError::GpuFailure) {
            errorKind_ = outcome.error == SearchError::GpuUnavailable
                             ? QStringLiteral("gpuUnavailable")
                             : QStringLiteral("gpuFailed");
            appendProgressLog(I18n::t("GPU 搜索失败：本次未回退到 CPU；请检查 GPU 状态后重试，或主动关闭 GPU 后改用 CPU 搜索。"));
            if (!outcome.errorDetail.empty())
                appendProgressLog(QStringLiteral("GPU detail: ") +
                                  QString::fromStdString(outcome.errorDetail));
        } else {
            errorKind_ = QStringLiteral("internal");
            appendProgressLog(I18n::t("搜索失败：内部错误。"));
        }
    } else if (outcome.cancelled) {
        phase_ = QStringLiteral("cancelled");
        if (bedrock) {
            appendProgressLog(
                I18n::t("搜索已停止 · 已扫描 %1 / %2 个区域 · 已找到小屋 %3 座 · 用时 %4 s")
                    .arg(formatCount(processed_))
                    .arg(formatCount(total_))
                    .arg(liveHits_)
                    .arg(QString::number(elapsed_, 'f', 2)));
        } else {
            appendProgressLog(
                I18n::t("搜索已停止 · 已扫描 %1 / %2 个区域 · 保留 %3 条结果 · 用时 %4 s")
                    .arg(formatCount(processed_))
                    .arg(formatCount(total_))
                    .arg(hits_.size())
                    .arg(QString::number(elapsed_, 'f', 2)));
        }
    } else {
        phase_ = QStringLiteral("completed");
        if (bedrock) {
            if (newCoverage.value(QStringLiteral("valid")).toBool()) {
                appendProgressLog(
                    I18n::t("搜索完成 · 最多覆盖 %1 座沼泽小屋 · 建议挂机点 (%2, %3) · 用时 %4 s")
                        .arg(newCoverage.value(QStringLiteral("count")).toInt())
                        .arg(formatCount(newCoverage.value(QStringLiteral("centerX")).toLongLong()))
                        .arg(formatCount(newCoverage.value(QStringLiteral("centerZ")).toLongLong()))
                        .arg(QString::number(elapsed_, 'f', 2)));
            } else {
                appendProgressLog(
                    I18n::t("搜索完成 · 未找到可覆盖的沼泽小屋（共找到 %1 座） · 用时 %2 s")
                        .arg(newCoverage.value(QStringLiteral("totalHuts")).toInt())
                        .arg(QString::number(elapsed_, 'f', 2)));
            }
        } else {
            appendProgressLog(I18n::t("搜索完成 · 命中 %1 条 · 用时 %2 s")
                                  .arg(hits_.size())
                                  .arg(QString::number(elapsed_, 'f', 2)));
        }
    }

    if (outcome.error != SearchError::None || gpuContractBroken) {
        const bool gpuFailure = gpuRun || outcome.error == SearchError::GpuUnavailable ||
                                outcome.error == SearchError::GpuFailure;
        const QString msg = gpuFailure
                                ? I18n::t("GPU 搜索失败：本次未回退到 CPU；请检查 GPU 状态后重试，或主动关闭 GPU 后改用 CPU 搜索。")
                                : I18n::t("搜索失败：内部错误。");
        addFeedback(0, msg);
        LogBus::error(logUtf8(msg + (outcome.errorDetail.empty()
                                         ? QString()
                                         : QStringLiteral(" | ") + QString::fromStdString(outcome.errorDetail))));
    } else if (outcome.cancelled) {
        const QString elapsedText = QString::number(elapsed_, 'f', 2);
        if (bedrock) {
            const QString msg = I18n::t("搜索已停止 · 用时 %1 s · 已找到小屋 %2 座")
                                    .arg(elapsedText)
                                    .arg(liveHits_);
            addFeedback(2, msg);
            LogBus::info(logUtf8(msg));
        } else {
            const QString msg = I18n::t("搜索已停止 · 用时 %1 s · 保留 %2 条结果")
                                    .arg(elapsedText)
                                    .arg(hits_.size());
            addFeedback(2, msg);
            LogBus::info(logUtf8(msg));
        }
    } else {
        QString msg;
        if (bedrock) {
            const bool valid = newCoverage.value(QStringLiteral("valid")).toBool();
            if (valid) {
                msg = I18n::t("搜索完成 · 覆盖 %1 座 · 用时 %2 s")
                          .arg(newCoverage.value(QStringLiteral("count")).toInt())
                          .arg(QString::number(elapsed_, 'f', 2));
            } else {
                msg = I18n::t("搜索完成 · 无覆盖方案 · 用时 %1 s")
                          .arg(QString::number(elapsed_, 'f', 2));
            }
        } else {
            msg = I18n::t("搜索完成 · 命中 %1 条 · 用时 %2 s")
                      .arg(hits_.size())
                      .arg(QString::number(elapsed_, 'f', 2));
        }
        addFeedback(2, msg);
        LogBus::info(logUtf8(msg + (outcome.usedGpu ? QStringLiteral(" · GPU") : QStringLiteral(" · CPU"))));
    }

    if (bedrock) {
        debugLog([&]() {
            return I18n::t("搜索收尾：用时 %1 s · 覆盖 %2 座 / 小屋 %3 座 · 已扫描 %4 / %5 区域 · 模式 %6")
                .arg(QString::number(elapsed_, 'f', 2))
                .arg(newCoverage.value(QStringLiteral("count")).toInt())
                .arg(newCoverage.value(QStringLiteral("totalHuts")).toInt())
                .arg(formatCount(processed_))
                .arg(formatCount(total_))
                .arg(outcome.usedGpu ? QStringLiteral("GPU") : QStringLiteral("CPU"));
        });
    } else {
        debugLog([&]() {
            return I18n::t("搜索收尾：用时 %1 s · 命中 %2 条 · 已扫描 %3 / %4 区域 · 模式 %5")
                .arg(QString::number(elapsed_, 'f', 2))
                .arg(hits_.size())
                .arg(formatCount(processed_))
                .arg(formatCount(total_))
                .arg(outcome.usedGpu ? QStringLiteral("GPU") : QStringLiteral("CPU"));
        });
    }

    if (bedrock) coverage_ = newCoverage;
    else coverage_ = defaultCoverageMap(resolveBedrockSpawnModel(info, bedrockSimDistance_),
                                        versionLabel());

    emit hitsChanged();
    emit coverageChanged();
    emit progressChanged();
    emit stateChanged();
}

void QmlBridge::clearResults() {
    if (running_ || cancelling_) return;
    resetSession();
    emit progressChanged();
    emit stateChanged();
}

void QmlBridge::clearError() {
    if (errorKind_.isEmpty()) return;
    errorKind_.clear();
    emit stateChanged();
}

bool QmlBridge::shutdown() {
    if (pollTimer_) pollTimer_->stop();
    // APP-16: closing the window must not wait for an in-flight OpenCL preflight
    // (cold kernel compilation can take seconds to tens of seconds). Drop its
    // result, give an almost-finished probe a brief chance to return cleanly,
    // otherwise detach it; the worker owns only its shared GpuProbeGate and the
    // process exits without joining it.
    if (gpuProbing_ || (gpuProbeThread_.joinable() && gpuProbeGate_ && gpuProbeGate_->running.load())) {
        abandonGpuProbe();
        if (gpuProbeThread_.joinable()) {
            const std::shared_ptr<GpuProbeGate> gate = gpuProbeGate_;
            // Short, wall-clock-bounded grace for a probe that is already
            // returning; a cold kernel compile is detached immediately after.
            QElapsedTimer grace;
            grace.start();
            while (gate && gate->running.load() && grace.elapsed() < 120) QThread::msleep(2);
            if (gate && gate->running.load()) gpuProbeThread_.detach();
            else gpuProbeThread_.join();
        }
        debugLog([this]() { return I18n::t("GPU 检测：窗口关闭，放弃等待并分离后台预检线程"); });
        emit gpuChanged();
        emit stateChanged();
    }
    if (running_ || job_.isRunning()) {
        job_.requestCancel();
        job_.wait();
        running_ = false;
        cancelling_ = false;
        phase_ = QStringLiteral("cancelled");
    }
    return true;
}

// ---------------------------------------------------------------------------
// Appearance / language
// ---------------------------------------------------------------------------

void QmlBridge::setDark(bool value) {
    if (dark_ == value) return;
    const bool oldValue = dark_;
    dark_ = value;
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    settings.setValue(QStringLiteral("ui/theme"), dark_ ? QStringLiteral("dark") : QStringLiteral("light"));
    emit darkChanged();
    logSettingChange("theme", oldValue ? QStringLiteral("dark") : QStringLiteral("light"),
                     value ? QStringLiteral("dark") : QStringLiteral("light"));
}

void QmlBridge::toggleTheme() {
    setDark(!dark_);
}

QString QmlBridge::locale() const {
    const QString current = I18n::instance().currentLocale();
    return current.isEmpty() ? QStringLiteral("zh_CN") : current;
}

QStringList QmlBridge::locales() const {
    return I18n::availableLocales();
}

bool QmlBridge::setLocale(const QString& locale) {
    if (!I18n::availableLocales().contains(locale)) {
        setErrorKind(QStringLiteral("translation"));
        addFeedback(0, I18n::t("界面语言加载失败：%1").arg(locale));
        LogBus::warning(logUtf8(I18n::t("界面语言加载失败：%1").arg(locale)));
        emit localeChanged();
        return false;
    }
    if (!I18n::instance().load(locale)) {
        setErrorKind(QStringLiteral("translation"));
        addFeedback(0, I18n::t("界面语言加载失败：%1").arg(locale));
        LogBus::warning(logUtf8(I18n::t("界面语言加载失败：%1").arg(locale)));
        emit localeChanged();
        return false;
    }
    QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
    settings.setValue(QStringLiteral("ui/language"), locale);
    if (errorKind_ == QStringLiteral("translation")) errorKind_.clear();
    LogBus::info(logUtf8(I18n::t("界面语言切换为 %1").arg(locale)));
    emit localeChanged();
    // APP-11: if the terminal still shows only its initial welcome, re-render
    // that welcome in the new language (user input / transcript are preserved).
    refreshTerminalWelcome();
    // C++-built display strings (scopeSummary, bedrockSpawnHint) are I18n::t()
    // values, not QML qsTranslate() bindings; QQmlEngine::retranslate() alone
    // does not re-evaluate them. Re-emit their NOTIFY signals on language
    // change so the whole window switches atomically at runtime.
    emit rangeChanged();
    emit bedrockSimDistanceChanged();
    emit stateChanged();
    return true;
}

// v0.5.9 approved "restore defaults" semantics: application-level preferences
// only (theme, system language, automatic CPU threads, and — on the Java
// workbench — a fresh GPU detection).  The workbench parameters, current
// results, logs and terminal are deliberately left untouched.  Returns false
// only when the caller must not reset (search running / GPU detection) or the
// system language could not be loaded (other defaults are still applied).
bool QmlBridge::resetPreferences() {
    if (running_ || cancelling_ || gpuProbing_) return false;
    setDark(false);
    if (threadSetting_ != 0) {
        threadSetting_ = 0;
        QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
        settings.setValue(QStringLiteral("search/threadSetting"), 0);
        emit threadSettingChanged();
    }
    bool languageOk = true;
    const QString sys = systemLocaleCode();
    if (I18n::instance().load(sys)) {
        QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
        settings.setValue(QStringLiteral("ui/language"), sys);
        if (errorKind_ == QStringLiteral("translation")) errorKind_.clear();
        emit localeChanged();
        refreshTerminalWelcome();
        emit rangeChanged();
        emit bedrockSimDistanceChanged();
    } else {
        languageOk = false;
        setErrorKind(QStringLiteral("translation"));
        const QString msg = I18n::t("界面语言加载失败：%1").arg(sys);
        addFeedback(0, msg);
        LogBus::warning(logUtf8(msg));
        emit localeChanged();
    }
    // On the Java workbench the default GPU preference is "enabled", which now
    // means a real on-demand detection; failure reverts to off and surfaces the
    // error.  On Bedrock the saved GPU preference is left untouched.
    if (platform_ == 0) {
        gpuEnabled_ = true;
        startGpuDetection();
    }
    if (languageOk) {
        addFeedback(2, I18n::t("已恢复默认设置（主题、语言、搜索线程；Java 会重新检测 GPU）"));
        LogBus::info(logUtf8(I18n::t("已恢复默认设置（主题/语言/搜索线程）")));
    } else {
        addFeedback(1, I18n::t("部分默认设置已恢复：界面语言保持当前"));
        LogBus::warning(logUtf8(I18n::t("恢复默认设置时界面语言加载失败，已保留当前语言")));
    }
    emit logChanged();
    emit stateChanged();
    return languageOk;
}

// ---------------------------------------------------------------------------
// Biome map (synchronous, debounced/cached by QML)
// ---------------------------------------------------------------------------

QVariantMap QmlBridge::biomeGrid(int x0, int z0, int x1, int z1, int cols, int rows) {
    QVariantMap out;
    out.insert(QStringLiteral("ok"), false);
    out.insert(QStringLiteral("error"), QString());
    out.insert(QStringLiteral("colors"), QVariantList{});
    out.insert(QStringLiteral("legend"), QVariantList{});
    out.insert(QStringLiteral("legendAll"), QVariantList{});
    out.insert(QStringLiteral("x0"), 0);
    out.insert(QStringLiteral("z0"), 0);
    out.insert(QStringLiteral("x1"), 0);
    out.insert(QStringLiteral("z1"), 0);
    out.insert(QStringLiteral("cols"), 0);
    out.insert(QStringLiteral("rows"), 0);
    out.insert(QStringLiteral("sampleY"), 63);
    out.insert(QStringLiteral("key"), QString());

    debugLog([this, x0, z0, x1, z1, cols, rows]() {
        return I18n::t("群系瓦片：请求 (%1, %2)–(%3, %4) · %5×%6 · 平台 %7 · 版本 %8")
            .arg(x0)
            .arg(z0)
            .arg(x1)
            .arg(z1)
            .arg(cols)
            .arg(rows)
            .arg(platform_ == 1 ? QStringLiteral("Bedrock") : QStringLiteral("Java"))
            .arg(versionId_);
    });

    if (cols < 1 || rows < 1 || cols > 256 || rows > 256) {
        out.insert(QStringLiteral("error"), QStringLiteral("invalid grid size"));
        return out;
    }
    const int cx0 = std::clamp(std::min(x0, x1), -kWorldBorder, kWorldBorder);
    const int cx1 = std::clamp(std::max(x0, x1), -kWorldBorder, kWorldBorder);
    const int cz0 = std::clamp(std::min(z0, z1), -kWorldBorder, kWorldBorder);
    const int cz1 = std::clamp(std::max(z0, z1), -kWorldBorder, kWorldBorder);
    if (cx0 > cx1 || cz0 > cz1 || cx0 == cx1 && x0 != x1) {
        out.insert(QStringLiteral("error"), QStringLiteral("grid bounds outside world border"));
        return out;
    }
    out.insert(QStringLiteral("x0"), cx0);
    out.insert(QStringLiteral("z0"), cz0);
    out.insert(QStringLiteral("x1"), cx1);
    out.insert(QStringLiteral("z1"), cz1);
    out.insert(QStringLiteral("cols"), cols);
    out.insert(QStringLiteral("rows"), rows);

    std::int64_t parsedSeed = 0;
    if (!parseSeed(seed_.trimmed().toStdString(), parsedSeed)) {
        out.insert(QStringLiteral("error"), QStringLiteral("invalid seed"));
        return out;
    }
    const VersionInfo* info = findVersion(versionId_);
    if (!info || info->platform != (platform_ == 1 ? Platform::Bedrock : Platform::Java)) {
        out.insert(QStringLiteral("error"), QStringLiteral("invalid version"));
        return out;
    }

    WorldGenSettings settings;
    settings.seed = parsedSeed;
    settings.platform = platform_ == 1 ? Platform::Bedrock : Platform::Java;
    settings.versionId = versionId_;
    settings.bedrockSimDistance = bedrockSimDistance_;
    // B-001a: worldType is a Java workbench preference; Bedrock always uses
    // default world generation (its map stays the default biome layout).
    const int effectiveWorldType = platform_ == 0 ? worldType_ : 0;
    settings.worldType = worldGenTypeFromInt(effectiveWorldType);
    const BiomeGrid grid = sampleBiomeGrid(settings, cx0, cz0, cx1, cz1, cols, rows);
    out.insert(QStringLiteral("ok"), grid.ok);
    out.insert(QStringLiteral("error"), QString::fromStdString(grid.error));
    if (grid.ok) {
        QVariantList colors;
        colors.reserve(static_cast<int>(grid.colors.size()));
        for (std::uint32_t rgb : grid.colors) colors.append(static_cast<int>(rgb & 0xFFFFFFu));
        out.insert(QStringLiteral("colors"), colors);
        QVariantList legend;
        for (const BiomeLegendEntry& e : grid.legend) {
            QVariantMap lm;
            lm.insert(QStringLiteral("id"), e.id);
            lm.insert(QStringLiteral("name"), QString::fromStdString(e.name));
            lm.insert(QStringLiteral("color"), static_cast<int>(e.rgb & 0xFFFFFFu));
            lm.insert(QStringLiteral("cells"), e.cells);
            legend.append(lm);
        }
        out.insert(QStringLiteral("legend"), legend);
        QVariantList legendAll;
        legendAll.reserve(static_cast<int>(grid.legendAll.size()));
        for (const BiomeLegendEntry& e : grid.legendAll) {
            QVariantMap lm;
            lm.insert(QStringLiteral("id"), e.id);
            lm.insert(QStringLiteral("name"), QString::fromStdString(e.name));
            lm.insert(QStringLiteral("color"), static_cast<int>(e.rgb & 0xFFFFFFu));
            lm.insert(QStringLiteral("cells"), e.cells);
            legendAll.append(lm);
        }
        out.insert(QStringLiteral("legendAll"), legendAll);
        debugLog([&grid, cols, rows]() {
            return I18n::t("群系瓦片：完成 %1×%2 · 颜色 %3 · 群系 %4")
                .arg(cols)
                .arg(rows)
                .arg(static_cast<int>(grid.colors.size()))
                .arg(static_cast<int>(grid.legendAll.size()));
        });
    } else {
        debugLog([&grid]() {
            return I18n::t("群系瓦片：采样失败 · %1").arg(QString::fromStdString(grid.error));
        });
    }
    out.insert(QStringLiteral("key"),
               QStringLiteral("%1|%2|%3|%4|%5,%6,%7,%8|%9x%10")
                   .arg(QString::number(static_cast<long long>(parsedSeed)))
                   .arg(platform_)
                   .arg(versionId_)
                   .arg(effectiveWorldType)
                   .arg(cx0)
                   .arg(cz0)
                   .arg(cx1)
                   .arg(cz1)
                   .arg(cols)
                   .arg(rows));
    return out;
}

// ---------------------------------------------------------------------------
// GPU / hardware panel
// ---------------------------------------------------------------------------

// Snapshot of every property whose NOTIFY is gpuChanged. Emitting only when
// this key changes makes every state transition consistent: platform / search
// tier / mode switches, enable/disable, and probe start/finish all go through
// refreshGpuChanged() (APP-01).
QString QmlBridge::gpuNotifyKey() const {
    return QStringList{
        gpuEnabled_ ? QStringLiteral("1") : QStringLiteral("0"),
        gpuProbing_ ? QStringLiteral("1") : QStringLiteral("0"),
        gpuChecked_ ? QStringLiteral("1") : QStringLiteral("0"),
        gpuAvailable_ ? QStringLiteral("1") : QStringLiteral("0"),
        gpuSelectable() ? QStringLiteral("1") : QStringLiteral("0"),
        gpuActive() ? QStringLiteral("1") : QStringLiteral("0"),
        searchUsesGpu_ ? QStringLiteral("1") : QStringLiteral("0"),
        gpuProbeError_,
        gpuDeviceName_,
        gpuArchitecture_,
    }.join(QChar(0x1f));
}

void QmlBridge::refreshGpuChanged() {
    const QString key = gpuNotifyKey();
    if (key == lastGpuNotifyKey_) return;
    const bool wasActive = lastGpuActive_;
    const bool wasSelectable = lastGpuSelectable_;
    lastGpuNotifyKey_ = key;
    lastGpuActive_ = gpuActive();
    lastGpuSelectable_ = gpuSelectable();
    emit gpuChanged();
    debugLog([this, wasActive, wasSelectable]() {
        return I18n::t("GPU 状态更新：gpuActive %1 → %2 · gpuSelectable %3 → %4 · gpuProbing=%5 · gpuAvailable=%6 · platform=%7 · javaSearchMode=%8")
            .arg(wasActive ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(gpuActive() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(wasSelectable ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(gpuSelectable() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(gpuProbing_ ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(gpuAvailable_ ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(platform_ == 1 ? QStringLiteral("Bedrock") : QStringLiteral("Java"))
            .arg(javaSearchMode_ == 1 ? QStringLiteral("exhaustive") : QStringLiteral("fast"));
    });
}

void QmlBridge::abandonGpuProbe() {
    // Invalidate any result that was already queued by the worker, then cut the
    // bridge pointer under the gate mutex so a late worker can never call in.
    ++gpuProbeGeneration_;
    if (gpuProbeGate_) {
        std::lock_guard<std::mutex> lock(gpuProbeGate_->mu);
        gpuProbeGate_->abandoned = true;
        gpuProbeGate_->bridge = nullptr;
    }
    gpuProbing_ = false;
}

void QmlBridge::refreshTerminalWelcome() {
    if (!terminalWelcomeActive_) return;
    const QString welcome = I18n::t(
        "WitchFinder 命令终端\n输入 help 查看命令；↑↓ 历史，Tab 补全。\n");
    if (welcome == terminalBuffer_) return;
    terminalBuffer_ = welcome;
    emit terminalBufferChanged();
}

bool QmlBridge::gpuSelectable() const {
    if (gpuProbing_ || !gpuAvailable_) return false;
    if (platform_ != 0 || mode_ != 0) return false;
    // GPU fast acceleration applies only to the Java native fast tier.
    return javaSearchMode_ == 0;
}

bool QmlBridge::gpuActive() const {
    return gpuEnabled_ && gpuAvailable_ && !gpuProbing_ && platform_ == 0 &&
           mode_ == 0 && javaSearchMode_ == 0;
}

bool QmlBridge::gpuToggleEnabled() const {
    // The switch attempts detection on enable; it must stay clickable after a
    // failed preflight so the user can retry.  It is also usable in exhaustive
    // mode (only a warning; GPU is retained for the next fast search).
    return !running_ && !cancelling_ && !gpuProbing_ && platform_ == 0;
}

void QmlBridge::startGpuDetection() {
    if (gpuProbing_ || running_ || cancelling_) return;
    if (gpuProbeThread_.joinable()) gpuProbeThread_.join();
    // A fresh hand-off gate per probe (APP-16): an abandoned (detached) earlier
    // probe still owns its old gate but can never reach the new bridge state.
    gpuProbeGate_ = std::make_shared<GpuProbeGate>();
    gpuProbeGate_->bridge = this;
    const std::shared_ptr<GpuProbeGate> gate = gpuProbeGate_;
    const std::uint64_t generation = ++gpuProbeGeneration_;
    gate->running.store(true);
    gpuProbing_ = true;
    gpuChecked_ = false;
    gpuProbeError_.clear();
    LogBus::info(logUtf8(I18n::t("GPU 检测开始")));
    emit stateChanged();
    gpuProbeThread_ = std::thread([gate, generation]() {
        const auto started = std::chrono::steady_clock::now();
        const java263::gpu::DeviceInfo info = java263::gpu::probe();
        const qint64 elapsedMs = static_cast<qint64>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started)
                .count());
        const bool available = info.available;
        const QString raw = available ? QString::fromStdString(info.name) : QString();
        const QString display =
            available ? friendlyGpuName(raw, QString::fromStdString(info.vendor)) : QString();
        const QString arch = available ? gpuArchitectureLabel(raw) : QString();
        QString error = available ? QString() : QString::fromStdString(info.error).trimmed();
        if (!available && error.isEmpty()) error = QStringLiteral("OpenCL preflight failed");
        {
            // Only queue while the gate is attached: the destructor/shutdown
            // take the same mutex before abandoning, so the bridge pointer can
            // never be dereferenced after it starts dying.
            std::lock_guard<std::mutex> lock(gate->mu);
            if (!gate->abandoned && gate->bridge != nullptr) {
                QmlBridge* bridge = gate->bridge;
                QMetaObject::invokeMethod(
                    bridge,
                    [bridge, generation, available, display, arch, error, elapsedMs]() {
                        // A queued result from an abandoned/older probe is ignored.
                        if (bridge->gpuProbeGeneration_ != generation) return;
                        bridge->finishGpuProbe(available, display, arch, error, elapsedMs);
                    },
                    Qt::QueuedConnection);
            }
        }
        gate->running.store(false);
    });
    debugLog([this]() {
        return I18n::t("GPU 检测：后台预检已提交（设备 + 上下文 + 全部内核）");
    });
    // gpuProbing is part of the gpuChanged snapshot; emit after the state flip.
    refreshGpuChanged();
}

void QmlBridge::finishGpuProbe(bool available, const QString& name, const QString& architecture,
                               const QString& error, qint64 elapsedMs) {
    if (!gpuProbing_) return;
    gpuProbing_ = false;
    gpuChecked_ = true;
    gpuAvailable_ = available;
    gpuDeviceName_ = available ? name : QString();
    gpuArchitecture_ = available ? architecture : QString();
    gpuProbeError_ = available ? QString() : error;
    if (!available) gpuEnabled_ = false;
    {
        QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
        settings.setValue(QStringLiteral("search/gpuEnabled"), gpuEnabled_);
    }
    if (available) {
        debugLog([name, architecture, elapsedMs]() {
            return I18n::t("GPU 检测完成：可用 · 设备 %1 · 架构 %2 · 用时 %3 ms")
                .arg(name)
                .arg(architecture.isEmpty() ? QStringLiteral("-") : architecture)
                .arg(elapsedMs);
        });
    } else {
        debugLog([elapsedMs]() {
            return I18n::t("GPU 检测完成：不可用 · 用时 %1 ms").arg(elapsedMs);
        });
    }
    if (available) {
        if (gpuEnabled_) {
            appendProgressLog(I18n::t("GPU 检测通过：%1；已切换到 GPU 模式。").arg(name));
            const QString msg = I18n::t("GPU 检测通过：%1；已切换到 GPU 模式。").arg(name);
            addFeedback(2, msg);
            LogBus::info(logUtf8(msg));
        } else {
            appendProgressLog(I18n::t("GPU 检测通过：%1。").arg(name));
            const QString msg = I18n::t("GPU 检测通过：%1。").arg(name);
            addFeedback(2, msg);
            LogBus::info(logUtf8(msg));
        }
    } else {
        QString shortErr = error.simplified();
        if (shortErr.size() > 180) shortErr = shortErr.left(177) + QStringLiteral("…");
        const QString msg = I18n::t("GPU 检测未通过：%1；已保持 CPU 模式。").arg(shortErr);
        appendProgressLog(msg);
        addFeedback(0, msg);
        LogBus::error(logUtf8(msg));
    }
    refreshGpuChanged();
    emit stateChanged();
}

void QmlBridge::setGpuEnabled(bool value) {
    if (running_ || cancelling_ || gpuProbing_) return;
    if (platform_ != 0) return;
    if (!value) {
        if (!gpuEnabled_) return;
        gpuEnabled_ = false;
        QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
        settings.setValue(QStringLiteral("search/gpuEnabled"), false);
        addFeedback(2, I18n::t("GPU 加速已关闭，后续使用 CPU。"));
        LogBus::info(logUtf8(I18n::t("GPU 加速已关闭")));
        refreshGpuChanged();
        emit stateChanged();
        logSettingChange("gpuEnabled", QStringLiteral("true"), QStringLiteral("false"));
        return;
    }
    // Already fully on: nothing to do.  Otherwise every attempt to switch GPU
    // on runs detection; the optimistic on-state reverts if it fails.
    if (gpuEnabled_ && gpuAvailable_) return;
    gpuEnabled_ = true;
    logSettingChange("gpuEnabled", QStringLiteral("false"), QStringLiteral("true"));
    startGpuDetection();
}

void QmlBridge::updateResourceUsage() {
    if (!monitor_) return;
    // PDH GPU-engine queries can take tens of milliseconds on some systems.
    // Sample on a worker thread so the 1 s resource tick never hitches the UI
    // (especially while animations/search progress are active).
    if (resourceBusy_.exchange(true)) return;
    if (resourceThread_.joinable()) resourceThread_.join();
    resourceThread_ = std::thread([this]() {
        const ResourceUsage u = monitor_->sample();
        QMetaObject::invokeMethod(
            this, [this, u]() { applyResourceUsage(u.cpuPercent, u.gpuPercent, u.ramPercent); },
            Qt::QueuedConnection);
        resourceBusy_.store(false);
    });
}

void QmlBridge::applyResourceUsage(double cpuValue, double gpuValue, double ramValue) {
    const int cpu = cpuValue >= 0.0 ? static_cast<int>(std::lround(cpuValue)) : -1;
    const int gpu = gpuValue >= 0.0 ? static_cast<int>(std::lround(gpuValue)) : -1;
    const int ram = ramValue >= 0.0 ? static_cast<int>(std::lround(ramValue)) : -1;
    const QString dash = QStringLiteral("—");
    const QString text = QStringLiteral("CPU %1 · GPU %2 · RAM %3")
                             .arg(cpu >= 0 ? QString::number(cpu) + QLatin1Char('%') : dash)
                             .arg(gpu >= 0 ? QString::number(gpu) + QLatin1Char('%') : dash)
                             .arg(ram >= 0 ? QString::number(ram) + QLatin1Char('%') : dash);
    if (cpu == cpuPercent_ && gpu == gpuPercent_ && ram == ramPercent_ && text == resourceText_) return;
    cpuPercent_ = cpu;
    gpuPercent_ = gpu;
    ramPercent_ = ram;
    resourceText_ = text;
    emit resourcesChanged();
}

// ---------------------------------------------------------------------------
// Clipboard / URLs / updates
// ---------------------------------------------------------------------------

void QmlBridge::copyText(const QString& text) {
    if (auto* clipboard = QGuiApplication::clipboard()) clipboard->setText(text);
}

void QmlBridge::openUrl(const QString& url) {
    const QUrl u(url);
    if (u.isValid() && (u.scheme() == QStringLiteral("https") || u.scheme() == QStringLiteral("http")) &&
        !u.host().isEmpty()) {
        QDesktopServices::openUrl(u);
    }
}

void QmlBridge::openReleasesPage() {
    const QString url = releaseUrl_.isEmpty()
                            ? QStringLiteral("https://github.com/PillerBean/WitchFinder/releases")
                            : releaseUrl_;
    openUrl(url);
}

void QmlBridge::checkForUpdates() {
    if (updateInFlight_) return;
    updateInFlight_ = true;
    updateState_ = QStringLiteral("checking");
    updateMessage_.clear();
    latestVersion_.clear();
    releaseUrl_.clear();
    emit updateStateChanged();
    debugLog([]() { return I18n::t("检查更新：请求 GitHub Releases 最新版"); });

    if (!network_) network_ = new QNetworkAccessManager(this);
    QNetworkRequest request(
        QUrl(QStringLiteral("https://api.github.com/repos/PillerBean/WitchFinder/releases/latest")));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("WitchFinder/") + QString::fromLatin1(kAppVersion));
    request.setRawHeader("Accept", "application/vnd.github+json");
    QNetworkReply* reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        applyUpdateReply(reply);
        reply->deleteLater();
    });
}

void QmlBridge::applyUpdateReply(QNetworkReply* reply) {
    updateInFlight_ = false;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (status == 200) {
        const QJsonObject obj = QJsonDocument::fromJson(body).object();
        latestVersion_ = obj.value(QStringLiteral("tag_name")).toString();
        releaseUrl_ = obj.value(QStringLiteral("html_url")).toString();
        if (latestVersion_.isEmpty()) {
            updateState_ = QStringLiteral("error");
            updateMessage_ = I18n::t("GitHub API 返回的 Release 信息缺少 tag_name。");
        } else if (versionGreater(latestVersion_, QString::fromLatin1(kAppVersion))) {
            updateState_ = QStringLiteral("available");
            updateMessage_.clear();
        } else {
            updateState_ = QStringLiteral("upToDate");
            updateMessage_.clear();
        }
    } else if (status == 404) {
        updateState_ = QStringLiteral("noRelease");
        updateMessage_.clear();
        latestVersion_.clear();
        releaseUrl_ = QStringLiteral("https://github.com/PillerBean/WitchFinder/releases");
    } else {
        updateState_ = QStringLiteral("error");
        // APP-08: localise the reason and keep Qt's raw errorString() as detail.
        const QString detail = reply->errorString().trimmed();
        if (status > 0) {
            if (detail.isEmpty()) {
                updateMessage_ = I18n::t("GitHub API 请求失败（HTTP %1）。").arg(status);
            } else {
                updateMessage_ = I18n::t("GitHub API 请求失败（HTTP %1）：%2").arg(status).arg(detail);
            }
        } else if (detail.isEmpty()) {
            updateMessage_ = I18n::t("无法连接 GitHub，请检查网络或代理后重试。");
        } else {
            updateMessage_ = I18n::t("无法连接 GitHub，请检查网络或代理后重试。（%1）").arg(detail);
        }
        releaseUrl_ = QStringLiteral("https://github.com/PillerBean/WitchFinder/releases");
    }
    debugLog([this, status]() {
        return I18n::t("检查更新：HTTP %1 · 状态 %2 · 最新版本 %3")
            .arg(status)
            .arg(updateState_)
            .arg(latestVersion_.isEmpty() ? QStringLiteral("-") : latestVersion_);
    });
    emit updateStateChanged();
}

// ---------------------------------------------------------------------------
// Command terminal (preview; basic commands are wired)
// ---------------------------------------------------------------------------

QVariantMap QmlBridge::completeCommand(const QString& text, int cursor) const {
    QVariantMap result;
    QStringList items;
    int replaceStart = 0;
    bool appendSpace = true;
    const int effectiveCursor = std::clamp(cursor, 0, static_cast<int>(text.size()));
    const QString before = text.left(effectiveCursor);

    if (before.contains(QLatin1Char(' '))) {
        const int tokenStart = before.lastIndexOf(QLatin1Char(' ')) + 1;
        replaceStart = tokenStart;
        const QString token = before.mid(tokenStart);
        const QString command = before.left(before.indexOf(QLatin1Char(' '))).trimmed().toLower();
        if (command == QStringLiteral("theme")) {
            for (const QString& v : {QStringLiteral("light"), QStringLiteral("dark")}) {
                if (v.startsWith(token)) items << v;
            }
            appendSpace = false;
        } else if (command == QStringLiteral("language")) {
            for (const QString& v : locales()) {
                if (v.startsWith(token)) items << v;
            }
            appendSpace = false;
        }
    } else {
        for (const QString& cmd : {QStringLiteral("help"), QStringLiteral("status"), QStringLiteral("version"),
                                   QStringLiteral("seed"), QStringLiteral("start"), QStringLiteral("cancel"),
                                   QStringLiteral("clear"), QStringLiteral("theme"), QStringLiteral("language")}) {
            if (cmd.startsWith(before.trimmed())) items << cmd;
        }
    }
    result.insert(QStringLiteral("items"), items);
    result.insert(QStringLiteral("replaceStart"), replaceStart);
    result.insert(QStringLiteral("appendSpace"), appendSpace);
    return result;
}

QString QmlBridge::runCommand(const QString& rawLine) {
    const QString line = rawLine.trimmed();
    if (line.isEmpty()) return QString();
    // A command (or "clear") is user input: the terminal no longer shows only
    // the initial welcome, so a later language switch must not rewrite it.
    terminalWelcomeActive_ = false;
    const int firstSpace = line.indexOf(QLatin1Char(' '));
    const QString cmd = (firstSpace < 0 ? line : line.left(firstSpace)).toLower();
    const QString arg = firstSpace < 0 ? QString() : line.mid(firstSpace + 1).trimmed();

    if (cmd == QStringLiteral("help")) {
        return I18n::t(
            "可用命令：help · status · version · seed <值> · start · cancel · clear · theme <light|dark> · language <zh_CN|zh_TW|en>\n以上基础命令可用。");
    }
    if (cmd == QStringLiteral("version")) {
        return QStringLiteral("WitchFinder v") + QString::fromLatin1(kAppVersion);
    }
    if (cmd == QStringLiteral("status")) {
        if (running_) {
            if (platform_ == 1) {
                return I18n::t("正在搜索… %1% · 已扫描 %2 / %3 · 已找到小屋 %4 座")
                    .arg(static_cast<int>(progress_ * 100.0))
                    .arg(processed_)
                    .arg(total_)
                    .arg(liveHits_);
            }
            return I18n::t("正在搜索… %1% · 已扫描 %2 / %3 · 命中 %4")
                .arg(static_cast<int>(progress_ * 100.0))
                .arg(processed_)
                .arg(total_)
                .arg(liveHits_);
        }
        QString phaseText = I18n::t("就绪");
        if (phase_ == QStringLiteral("completed")) phaseText = I18n::t("已完成");
        else if (phase_ == QStringLiteral("cancelled")) phaseText = I18n::t("已停止");
        else if (phase_ == QStringLiteral("failed")) phaseText = I18n::t("失败");
        if (platform_ == 1) {
            return I18n::t("阶段：%1 · 平台 Bedrock %2 · 覆盖 %3 座 / 小屋 %4 座 · 用时 %5 s")
                .arg(phaseText)
                .arg(versionLabel())
                .arg(coverage_.value(QStringLiteral("count")).toInt())
                .arg(coverage_.value(QStringLiteral("totalHuts")).toInt())
                .arg(QString::number(elapsed_, 'f', 2));
        }
        return I18n::t("阶段：%1 · 平台 Java %2 · 结果 %3 条 · 用时 %4 s")
            .arg(phaseText)
            .arg(versionLabel())
            .arg(hits_.size())
            .arg(QString::number(elapsed_, 'f', 2));
    }
    if (cmd == QStringLiteral("seed")) {
        if (running_ || cancelling_) return I18n::t("搜索进行中，暂时不能修改种子。");
        if (arg.isEmpty()) return I18n::t("用法：seed <世界种子>");
        setSeed(arg);
        return I18n::t("世界种子已设为 %1。").arg(seed_);
    }
    if (cmd == QStringLiteral("start")) {
        if (running_) return I18n::t("正在搜索中，请稍候。");
        const QString block = startBlockReason();
        if (!block.isEmpty()) {
            // Mirror start(): the same blocked path must set the same errorKind
            // (and feedback level) so the terminal and the start button agree.
            if (block == QStringLiteral("emptySeed") || block == QStringLiteral("invalidSeed"))
                setErrorKind(QStringLiteral("invalidSeed"));
            const int level = (block == QStringLiteral("gpuUnavailable") ||
                               block == QStringLiteral("invalidVersion")) ? 0 : 1;
            const QString msg = startBlockMessage(block);
            addFeedback(level, msg);
            LogBus::warning(logUtf8(msg));
            return msg;
        }
        start();
        return I18n::t("已开始搜索。");
    }
    if (cmd == QStringLiteral("cancel")) {
        if (!running_) return I18n::t("当前没有正在运行的搜索。");
        cancel();
        return I18n::t("已请求停止搜索。");
    }
    if (cmd == QStringLiteral("clear")) {
        if (running_) return I18n::t("搜索进行中，暂不能清空结果。");
        clearResults();
        terminalBuffer_.clear();
        emit terminalBufferChanged();
        return QStringLiteral("__CLEAR__");
    }
    if (cmd == QStringLiteral("theme")) {
        if (arg == QStringLiteral("dark")) {
            setDark(true);
            return I18n::t("主题已切换为深色。");
        }
        if (arg == QStringLiteral("light")) {
            setDark(false);
            return I18n::t("主题已切换为浅色。");
        }
        return I18n::t("用法：theme <light|dark>");
    }
    if (cmd == QStringLiteral("language")) {
        if (arg.isEmpty()) return I18n::t("用法：language <zh_CN|zh_TW|en>");
        if (setLocale(arg)) return I18n::t("界面语言已切换为 %1。").arg(arg);
        return I18n::t("无法加载语言文件：%1").arg(arg);
    }
    const QString unknown = I18n::t("未知命令：%1。输入 help 查看命令。").arg(cmd);
    addFeedback(1, unknown);
    LogBus::warning(logUtf8(unknown));
    return unknown;
}

}  // namespace witchfinder
