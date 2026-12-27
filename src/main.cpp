#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTextStream>
#include <QTimer>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

#include "core/model/types.h"
#include "core/worldgen/version_registry.h"
#include "ui/i18n.h"
#include "ui/qml_bridge.h"

namespace {

QString normalizedVersionLabel(QString s) {
    s = s.trimmed();
    s.replace(QChar(0x2013), QLatin1Char('-'));
    s.replace(QChar(0x2014), QLatin1Char('-'));
    return s;
}

int versionIdFromEnv(const QString& text, int platform) {
    const QString wanted = normalizedVersionLabel(text);
    const witchfinder::Platform p = platform == 1 ? witchfinder::Platform::Bedrock
                                                  : witchfinder::Platform::Java;
    const witchfinder::VersionInfo* prefixMatch = nullptr;
    for (const witchfinder::VersionInfo& v : witchfinder::allVersions()) {
        if (v.platform != p) continue;
        const QString label = normalizedVersionLabel(QString::fromUtf8(v.label));
        if (label.compare(wanted, Qt::CaseInsensitive) == 0) return v.id;
        const QString first = label.section(QLatin1Char('-'), 0, 0).trimmed();
        if (!prefixMatch && first.compare(wanted, Qt::CaseInsensitive) == 0) prefixMatch = &v;
    }
    return prefixMatch ? prefixMatch->id : -1;
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("PillerBean"));
    QCoreApplication::setApplicationName(QStringLiteral("WitchFinder"));
    QCoreApplication::setApplicationVersion(QString::fromUtf8(witchfinder::kAppVersion));

    // SlimeFinder's QML UI uses the Basic style with heavily customised controls.
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    witchfinder::I18n::instance().initialize();
    // QA/developer hook: start from factory defaults (theme=light,
    // language=system, platform=Java, version=latest, center 0/0, radius
    // 262144, simulation distance 4). Applied before the bridge reads settings.
    if (qEnvironmentVariableIsSet("WITCHFINDER_RESET_SETTINGS") &&
        qEnvironmentVariableIntValue("WITCHFINDER_RESET_SETTINGS") != 0) {
        QSettings settings(QStringLiteral("PillerBean"), QStringLiteral("WitchFinder"));
        settings.clear();
        settings.sync();
    }
    witchfinder::QmlBridge bridge;

    // Developer/QA hooks (all optional): set initial seed/page/overlay/state so
    // screenshots and smoke tests can be driven reproducibly.
    if (qEnvironmentVariableIsSet("WITCHFINDER_DARK")) {
        bridge.setDark(qEnvironmentVariableIntValue("WITCHFINDER_DARK") != 0);
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOCALE")) {
        // QmlBridge applies WITCHFINDER_LOCALE before the startup log and the
        // initial GPU probe; only re-apply when it could not be adopted (e.g.
        // an invalid locale or a missing catalog) so the error feedback still
        // reaches the UI without logging the switch twice.
        const QString envLocale = qEnvironmentVariable("WITCHFINDER_LOCALE");
        if (bridge.locale() != envLocale) bridge.setLocale(envLocale);
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_PLATFORM")) {
        bridge.setPlatform(qEnvironmentVariableIntValue("WITCHFINDER_PLATFORM"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_JAVA_MODE")) {
        bridge.setJavaSearchMode(qEnvironmentVariableIntValue("WITCHFINDER_JAVA_MODE"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_WORLD_TYPE")) {
        // B-001a QA hook: 0 = default, 1 = large biomes, 2 = single swamp
        // (biome-map preview only; non-default search is blocked).
        bridge.setWorldType(qEnvironmentVariableIntValue("WITCHFINDER_WORLD_TYPE"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_CENTER_X")) {
        bridge.setCenterX(qEnvironmentVariable("WITCHFINDER_CENTER_X"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_CENTER_Z")) {
        bridge.setCenterZ(qEnvironmentVariable("WITCHFINDER_CENTER_Z"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_RADIUS")) {
        bridge.setRadius(qEnvironmentVariable("WITCHFINDER_RADIUS"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOWY_MIN")) {
        bridge.setLowYMin(qEnvironmentVariable("WITCHFINDER_LOWY_MIN"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOWY_MAX")) {
        bridge.setLowYMax(qEnvironmentVariable("WITCHFINDER_LOWY_MAX"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_SIM_DISTANCE")) {
        bridge.setBedrockSimDistance(qEnvironmentVariableIntValue("WITCHFINDER_SIM_DISTANCE"));
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_VERSION")) {
        const int id = versionIdFromEnv(qEnvironmentVariable("WITCHFINDER_VERSION"), bridge.platform());
        if (id >= 0) bridge.setVersionId(id);
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_SEED")) {
        bridge.setSeed(qEnvironmentVariable("WITCHFINDER_SEED"));
    }
    // QA hooks: opt in to the real diagnostic log (default off) and pick its mode
    // so smoke screenshots can capture both the disabled and enabled log tabs.
    // QmlBridge already applied these before initLogging()/the startup probe;
    // only retry when the stored state differs (e.g. log init failed).
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOG_MODE")) {
        const int want =
            qEnvironmentVariable("WITCHFINDER_LOG_MODE") == QStringLiteral("detailed") ? 1 : 0;
        if (bridge.logMode() != want) bridge.setLogMode(want);
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOG")) {
        const bool want = qEnvironmentVariableIntValue("WITCHFINDER_LOG") != 0;
        if (bridge.logEnabled() != want) bridge.setLogEnabled(want);
    }

    QQmlApplicationEngine engine;
    // QML does not re-evaluate qsTranslate() bindings on its own after a new
    // translator is installed; QQmlEngine::retranslate() is the documented hook
    // (covers settings, terminal "language", env hooks and resetPreferences).
    QObject::connect(&bridge, &witchfinder::QmlBridge::localeChanged, &engine,
                     &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &bridge);
    engine.rootContext()->setContextProperty(QStringLiteral("initialPage"),
                                             qEnvironmentVariableIntValue("WITCHFINDER_PAGE"));
    engine.rootContext()->setContextProperty(QStringLiteral("initialSettingsCategory"),
                                             qEnvironmentVariableIntValue("WITCHFINDER_SETTINGS_CATEGORY"));
    engine.rootContext()->setContextProperty(QStringLiteral("initialActivity"),
                                             qEnvironmentVariableIntValue("WITCHFINDER_ACTIVITY"));
    engine.rootContext()->setContextProperty(QStringLiteral("initialActivityTab"),
                                             qEnvironmentVariableIntValue("WITCHFINDER_ACTIVITY_TAB"));
    engine.rootContext()->setContextProperty(QStringLiteral("initialOverlay"),
                                             qEnvironmentVariable("WITCHFINDER_OVERLAY"));
    engine.rootContext()->setContextProperty(QStringLiteral("initialWidth"),
                                             qEnvironmentVariableIntValue("WITCHFINDER_WIDTH"));
    engine.rootContext()->setContextProperty(QStringLiteral("initialHeight"),
                                             qEnvironmentVariableIntValue("WITCHFINDER_HEIGHT"));

    engine.loadFromModule(QStringLiteral("WitchFinder"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "WitchFinder: QML root failed to load";
        return 1;
    }
    if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
        window->setIcon(QIcon(QStringLiteral(":/icons/brand-mark.png")));
    }

    if (qEnvironmentVariableIsSet("WITCHFINDER_AUTOSTART")) {
        // Wait for the asynchronous full GPU preflight before auto-starting;
        // the hard GPU gate would otherwise block the start while probing.
        auto* autoTimer = new QTimer(&app);
        autoTimer->setInterval(100);
        QObject::connect(autoTimer, &QTimer::timeout, &bridge,
                         [&bridge, autoTimer]() {
                             if (bridge.gpuProbing()) return;
                             autoTimer->stop();
                             bridge.start();
                         });
        QTimer::singleShot(900, &bridge, [autoTimer]() { autoTimer->start(); });
    }
    // QA hook: exercise runtime language switching (QML LanguageChange retranslation).
    if (qEnvironmentVariableIsSet("WITCHFINDER_LOCALE_AFTER")) {
        const QString locale = qEnvironmentVariable("WITCHFINDER_LOCALE_AFTER");
        const int delay = qEnvironmentVariableIntValue("WITCHFINDER_LOCALE_AFTER_MS") > 0
                              ? qEnvironmentVariableIntValue("WITCHFINDER_LOCALE_AFTER_MS")
                              : 1400;
        QTimer::singleShot(delay, &bridge, [&bridge, locale]() { bridge.setLocale(locale); });
    }
    if (qEnvironmentVariableIsSet("WITCHFINDER_CHECK_UPDATES")) {
        QTimer::singleShot(1200, &bridge, [&bridge]() { bridge.checkForUpdates(); });
    }
    // Optional QA frame-time probe: while a search is running, record frameSwapped
    // timestamps and write gap statistics on quit.  Used to verify that the UI
    // stays fluid during GPU and CPU searches (frames over 33/50 ms, p95, max).
    const QString frameLogPath = qEnvironmentVariable("WITCHFINDER_FRAME_LOG");
    if (!frameLogPath.isEmpty()) {
        if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
            auto* frameStamps = new QVector<qint64>();
            auto* frameClock = new QElapsedTimer();
            frameClock->start();
            QObject::connect(window, &QQuickWindow::frameSwapped, &app,
                             [frameStamps, frameClock, &bridge]() {
                                 if (bridge.running()) frameStamps->append(frameClock->elapsed());
                             });
            QObject::connect(&app, &QCoreApplication::aboutToQuit, &app,
                             [frameStamps, frameClock, frameLogPath]() {
                                 QVector<qint64> gaps;
                                 for (int i = 1; i < frameStamps->size(); ++i)
                                     gaps.append(frameStamps->at(i) - frameStamps->at(i - 1));
                                 std::sort(gaps.begin(), gaps.end());
                                 auto percentile = [&gaps](double p) -> qint64 {
                                     if (gaps.isEmpty()) return 0;
                                     const int n = static_cast<int>(gaps.size());
                                     const int i = std::clamp(
                                         static_cast<int>(std::lround(p * (n - 1))), 0, n - 1);
                                     return gaps.at(i);
                                 };
                                 double avg = 0.0;
                                 for (qint64 g : gaps) avg += static_cast<double>(g);
                                 if (!gaps.isEmpty()) avg /= static_cast<double>(gaps.size());
                                 int over33 = 0, over50 = 0;
                                 for (qint64 g : gaps) {
                                     if (g > 33) ++over33;
                                     if (g > 50) ++over50;
                                 }
                                 const qint64 span =
                                     frameStamps->size() > 1
                                         ? frameStamps->last() - frameStamps->first() : 0;
                                 QFile f(frameLogPath);
                                 if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                                     QTextStream out(&f);
                                     out << "frames=" << gaps.size() << "\n";
                                     out << "span_ms=" << span << "\n";
                                     out << "avg_gap_ms=" << QString::number(avg, 'f', 2) << "\n";
                                     out << "p50_gap_ms=" << percentile(0.50) << "\n";
                                     out << "p95_gap_ms=" << percentile(0.95) << "\n";
                                     out << "p99_gap_ms=" << percentile(0.99) << "\n";
                                     out << "max_gap_ms=" << (gaps.isEmpty() ? 0 : gaps.last()) << "\n";
                                     out << "over_33ms=" << over33 << "\n";
                                     out << "over_50ms=" << over50 << "\n";
                                     out << "fps="
                                         << QString::number(gaps.isEmpty() || span <= 0
                                                                ? 0.0
                                                                : gaps.size() * 1000.0 / span,
                                                            'f', 1)
                                         << "\n";
                                 }
                                 delete frameStamps;
                                 delete frameClock;
                             });
        }
    }
    // Optional QA/screenshot hook: grab the QML window contents to a PNG and quit.
    const QString shotPath = qEnvironmentVariable("WITCHFINDER_SHOT");
    if (!shotPath.isEmpty()) {
        const int delay = qEnvironmentVariableIntValue("WITCHFINDER_SHOT_DELAY") > 0
                              ? qEnvironmentVariableIntValue("WITCHFINDER_SHOT_DELAY")
                              : 1500;
        QTimer::singleShot(delay, &app, [&engine, &app, shotPath]() {
            if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
                window->grabWindow().save(shotPath);
            }
            app.quit();
        });
    }

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &bridge, [&bridge]() { bridge.shutdown(); });
    const int rc = app.exec();

#ifdef _WIN32
    // Work around a third-party exit crash observed on some Radeon systems:
    // the AMD Radeon Settings host-service hook (amdihk64.dll) can fault while
    // it is unloaded during normal process teardown (BEX64 / 0xC0000005 in
    // "amdihk64.dll_unloaded"). All application cleanup (search cancel/wait,
    // QSettings writes, QML window close) has already completed before exec()
    // returns. When that hook is present, terminate without DLL detach
    // notifications instead of letting a driver bug mascarade as an app crash.
    if (GetModuleHandleW(L"amdihk64.dll") != nullptr) {
        std::fflush(nullptr);
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(rc));
        return rc;  // unreachable; keeps compilers happy
    }
#endif
    return rc;
}
