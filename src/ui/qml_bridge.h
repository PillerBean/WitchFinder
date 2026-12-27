#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <memory>
#include <cstdint>
#include <thread>
#include <atomic>

#include "app/search_job.h"
#include "core/model/types.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace witchfinder {

class ResourceMonitor;
struct GpuProbeGate;

/// Qt/QML presentation adapter for WitchFinder v0.3.
///
/// Owns the SearchJob and all UI-facing state. The core/app layers stay free of
/// Qt: this class is the only place where core types are turned into QML
/// properties/signals. QML binds to the context property named "backend".
class QmlBridge : public QObject {
    Q_OBJECT

    // ---- Search inputs / scope ----
    Q_PROPERTY(QString seed READ seed WRITE setSeed NOTIFY seedChanged)
    Q_PROPERTY(int platform READ platform WRITE setPlatform NOTIFY platformChanged)  // 0 Java, 1 Bedrock
    Q_PROPERTY(int versionId READ versionId WRITE setVersionId NOTIFY versionChanged)
    Q_PROPERTY(QVariantList versionOptions READ versionOptions NOTIFY versionChanged)
    Q_PROPERTY(QString versionLabel READ versionLabel NOTIFY versionChanged)
    Q_PROPERTY(QString version READ versionLabel NOTIFY versionChanged)  // v0.2 alias; prefer versionLabel
    Q_PROPERTY(bool javaExact READ javaExact NOTIFY versionChanged)
    Q_PROPERTY(QString javaPrecisionHint READ javaPrecisionHint NOTIFY rangeChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)  // 0 low-Y/coverage, 1 farm planning preview (Java)
    Q_PROPERTY(int threshold READ threshold NOTIFY rangeChanged)
    Q_PROPERTY(QString lowYMax READ lowYMax WRITE setLowYMax NOTIFY rangeChanged)
    Q_PROPERTY(QString lowYMin READ lowYMin WRITE setLowYMin NOTIFY rangeChanged)
    Q_PROPERTY(QString maxResults READ maxResults WRITE setMaxResults NOTIFY rangeChanged)
    Q_PROPERTY(int javaSearchMode READ javaSearchMode WRITE setJavaSearchMode NOTIFY javaSearchModeChanged)
    // B-001a: 0 = default, 1 = large biomes, 2 = single swamp (biome map preview only; Java).
    Q_PROPERTY(int worldType READ worldType WRITE setWorldType NOTIFY worldTypeChanged)
    Q_PROPERTY(double exhaustiveEtaSeconds READ exhaustiveEtaSeconds NOTIFY rangeChanged)
    Q_PROPERTY(QString centerX READ centerX WRITE setCenterX NOTIFY rangeChanged)
    Q_PROPERTY(QString centerZ READ centerZ WRITE setCenterZ NOTIFY rangeChanged)
    Q_PROPERTY(QString radius READ radius WRITE setRadius NOTIFY rangeChanged)
    Q_PROPERTY(int radiusMax READ radiusMax NOTIFY rangeChanged)
    Q_PROPERTY(bool radiusClipped READ radiusClipped NOTIFY rangeChanged)
    Q_PROPERTY(QString scopeSummary READ scopeSummary NOTIFY rangeChanged)
    Q_PROPERTY(int searchMinX READ searchMinX NOTIFY rangeChanged)
    Q_PROPERTY(int searchMaxX READ searchMaxX NOTIFY rangeChanged)
    Q_PROPERTY(int searchMinZ READ searchMinZ NOTIFY rangeChanged)
    Q_PROPERTY(int searchMaxZ READ searchMaxZ NOTIFY rangeChanged)
    Q_PROPERTY(int searchWidth READ searchWidth NOTIFY rangeChanged)
    Q_PROPERTY(int searchHeight READ searchHeight NOTIFY rangeChanged)
    Q_PROPERTY(int searchCenterX READ searchCenterX NOTIFY rangeChanged)
    Q_PROPERTY(int searchCenterZ READ searchCenterZ NOTIFY rangeChanged)
    Q_PROPERTY(int regionMinX READ regionMinX NOTIFY rangeChanged)
    Q_PROPERTY(int regionMaxX READ regionMaxX NOTIFY rangeChanged)
    Q_PROPERTY(int regionMinZ READ regionMinZ NOTIFY rangeChanged)
    Q_PROPERTY(int regionMaxZ READ regionMaxZ NOTIFY rangeChanged)
    Q_PROPERTY(qint64 regionCount READ regionCount NOTIFY rangeChanged)
    Q_PROPERTY(int blockExtent READ blockExtent NOTIFY rangeChanged)
    Q_PROPERTY(int gridColumns READ gridColumns NOTIFY rangeChanged)
    Q_PROPERTY(int threadCount READ threadCount NOTIFY threadSettingChanged)
    Q_PROPERTY(int hardwareThreads READ hardwareThreads CONSTANT)
    Q_PROPERTY(int threadSetting READ threadSetting WRITE setThreadSetting NOTIFY threadSettingChanged)
    Q_PROPERTY(int autoThreadCount READ autoThreadCount NOTIFY threadSettingChanged)
    Q_PROPERTY(int bedrockSimDistance READ bedrockSimDistance WRITE setBedrockSimDistance NOTIFY bedrockSimDistanceChanged)
    Q_PROPERTY(QString bedrockSpawnHint READ bedrockSpawnHint NOTIFY bedrockSimDistanceChanged)
    Q_PROPERTY(bool isBedrock READ isBedrock NOTIFY platformChanged)
    Q_PROPERTY(bool supportsLowY READ supportsLowY NOTIFY platformChanged)

    // ---- Appearance / language ----
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(QString locale READ locale NOTIFY localeChanged)
    Q_PROPERTY(QStringList locales READ locales CONSTANT)

    // ---- Search session ----
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY stateChanged)
    Q_PROPERTY(bool searchRunning READ running NOTIFY stateChanged)
    Q_PROPERTY(QString phase READ phase NOTIFY stateChanged)
    Q_PROPERTY(bool canStart READ canStart NOTIFY stateChanged)
    Q_PROPERTY(QString startBlockReason READ startBlockReason NOTIFY stateChanged)
    Q_PROPERTY(QString errorKind READ errorKind NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(qint64 processed READ processed NOTIFY progressChanged)
    Q_PROPERTY(qint64 total READ total NOTIFY progressChanged)
    Q_PROPERTY(int liveHits READ liveHits NOTIFY progressChanged)
    Q_PROPERTY(double elapsedSeconds READ elapsedSeconds NOTIFY progressChanged)
    Q_PROPERTY(int resultCount READ resultCount NOTIFY hitsChanged)
    Q_PROPERTY(QVariantList hits READ hits NOTIFY hitsChanged)
    Q_PROPERTY(QVariantMap coverage READ coverage NOTIFY coverageChanged)

    // ---- Activity dock ----
    Q_PROPERTY(QString progressLog READ progressLog NOTIFY progressLogChanged)
    Q_PROPERTY(QString feedbackLog READ feedbackLog NOTIFY feedbackLogChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logTextChanged)
    Q_PROPERTY(QString terminalBuffer READ terminalBuffer NOTIFY terminalBufferChanged)
    Q_PROPERTY(QVariantList feedbackEntries READ feedbackEntries NOTIFY feedbackLogChanged)
    Q_PROPERTY(int feedbackWarningCount READ feedbackWarningCount NOTIFY feedbackLogChanged)
    Q_PROPERTY(int feedbackErrorCount READ feedbackErrorCount NOTIFY feedbackLogChanged)
    Q_PROPERTY(bool logEnabled READ logEnabled WRITE setLogEnabled NOTIFY logChanged)
    Q_PROPERTY(int logMode READ logMode WRITE setLogMode NOTIFY logChanged)
    Q_PROPERTY(int logFilter READ logFilter WRITE setLogFilter NOTIFY logChanged)
    Q_PROPERTY(int logCount READ logCount NOTIFY logChanged)
    Q_PROPERTY(int logDropped READ logDropped NOTIFY logChanged)
    Q_PROPERTY(QString logFile READ logFile NOTIFY logChanged)
    Q_PROPERTY(QString logError READ logError NOTIFY logChanged)

    // ---- GPU / hardware panel (hard GPU-only Java fast search) ----
    Q_PROPERTY(bool gpuEnabled READ gpuEnabled WRITE setGpuEnabled NOTIFY gpuChanged)
    Q_PROPERTY(bool gpuProbing READ gpuProbing NOTIFY gpuChanged)
    Q_PROPERTY(bool gpuChecked READ gpuChecked NOTIFY gpuChanged)
    Q_PROPERTY(bool gpuAvailable READ gpuAvailable NOTIFY gpuChanged)
    Q_PROPERTY(bool gpuSelectable READ gpuSelectable NOTIFY gpuChanged)
    Q_PROPERTY(bool gpuActive READ gpuActive NOTIFY gpuChanged)
    Q_PROPERTY(bool gpuToggleEnabled READ gpuToggleEnabled NOTIFY stateChanged)
    Q_PROPERTY(QString gpuProbeError READ gpuProbeError NOTIFY gpuChanged)
    Q_PROPERTY(bool searchUsesGpu READ searchUsesGpu NOTIFY gpuChanged)
    Q_PROPERTY(QString gpuDeviceName READ gpuDeviceName NOTIFY gpuChanged)
    Q_PROPERTY(QString gpuArchitecture READ gpuArchitecture NOTIFY gpuChanged)
    Q_PROPERTY(QString resourceText READ resourceText NOTIFY resourcesChanged)
    Q_PROPERTY(int cpuPercent READ cpuPercent NOTIFY resourcesChanged)
    Q_PROPERTY(int gpuPercent READ gpuPercent NOTIFY resourcesChanged)
    Q_PROPERTY(int ramPercent READ ramPercent NOTIFY resourcesChanged)

    // ---- Check for updates (GitHub Releases only) ----
    Q_PROPERTY(QString updateState READ updateState NOTIFY updateStateChanged)
    Q_PROPERTY(QString updateMessage READ updateMessage NOTIFY updateStateChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateStateChanged)
    Q_PROPERTY(QString releaseUrl READ releaseUrl NOTIFY updateStateChanged)

public:
    /// Hard cap for the feedback ring. The oldest entries and their formatted
    /// log lines are dropped together, so feedbackLog / "copy all" always
    /// describe exactly the entries still listed in feedbackEntries.
    static constexpr int kFeedbackMaxEntries = 2000;

    explicit QmlBridge(QObject* parent = nullptr);
    ~QmlBridge() override;

    // -- inputs / scope --
    QString seed() const { return seed_; }
    void setSeed(const QString& value);
    int platform() const { return platform_; }
    void setPlatform(int value);
    int versionId() const { return versionId_; }
    void setVersionId(int value);
    QVariantList versionOptions() const;
    QString versionLabel() const;
    bool javaExact() const;
    QString javaPrecisionHint() const;
    int mode() const { return mode_; }
    void setMode(int value);
    int threshold() const;
    QString lowYMax() const { return lowYMax_; }
    void setLowYMax(const QString& value);
    QString lowYMin() const { return lowYMin_; }
    QString maxResults() const { return maxResults_; }
    void setLowYMin(const QString& value);
    void setMaxResults(const QString& value);
    int javaSearchMode() const { return javaSearchMode_; }
    void setJavaSearchMode(int value);
    int worldType() const { return worldType_; }
    void setWorldType(int value);
    double exhaustiveEtaSeconds() const;
    QString centerX() const { return centerX_; }
    QString centerZ() const { return centerZ_; }
    QString radius() const { return radius_; }
    void setCenterX(const QString& value);
    void setCenterZ(const QString& value);
    void setRadius(const QString& value);
    int radiusMax() const;
    bool radiusClipped() const;
    QString scopeSummary() const;
    int searchMinX() const;
    int searchMaxX() const;
    int searchMinZ() const;
    int searchMaxZ() const;
    int searchWidth() const;
    int searchHeight() const;
    int searchCenterX() const;
    int searchCenterZ() const;
    int regionMinX() const;
    int regionMaxX() const;
    int regionMinZ() const;
    int regionMaxZ() const;
    qint64 regionCount() const;
    int blockExtent() const;
    int gridColumns() const;
    int threadCount() const;
    int hardwareThreads() const;
    int threadSetting() const { return threadSetting_; }
    int autoThreadCount() const;
    void setThreadSetting(int value);
    int bedrockSimDistance() const { return bedrockSimDistance_; }
    void setBedrockSimDistance(int value);
    QString bedrockSpawnHint() const;
    bool isBedrock() const { return platform_ == 1; }
    bool supportsLowY() const { return platform_ == 0; }

    // -- appearance / language --
    bool dark() const { return dark_; }
    void setDark(bool value);
    QString locale() const;
    QStringList locales() const;

    // -- session --
    bool running() const;
    bool cancelling() const;
    QString phase() const { return phase_; }
    bool canStart() const;
    QString startBlockReason() const;
    QString errorKind() const { return errorKind_; }
    double progress() const { return progress_; }
    qint64 processed() const { return processed_; }
    qint64 total() const { return total_; }
    int liveHits() const { return liveHits_; }
    double elapsedSeconds() const { return elapsed_; }
    int resultCount() const { return hits_.size(); }
    QVariantList hits() const { return hits_; }
    QVariantMap coverage() const { return coverage_; }

    // -- activity --
    QString progressLog() const { return progressLog_; }
    QString feedbackLog() const { return feedbackLog_; }
    QString logText() const { return logText_; }
    QString terminalBuffer() const { return terminalBuffer_; }
    QVariantList feedbackEntries() const { return feedbackEntries_; }
    int feedbackWarningCount() const { return feedbackWarningCount_; }
    int feedbackErrorCount() const { return feedbackErrorCount_; }
    bool logEnabled() const { return logEnabled_; }
    int logMode() const { return logMode_; }
    int logFilter() const { return logFilter_; }
    int logCount() const { return logCount_; }
    int logDropped() const { return logDropped_; }
    QString logFile() const { return logFile_; }
    QString logError() const { return logError_; }
    void setLogEnabled(bool value);
    void setLogMode(int value);
    void setLogFilter(int value);

    // -- GPU / hardware --
    bool gpuEnabled() const { return gpuEnabled_; }
    void setGpuEnabled(bool value);
    bool gpuProbing() const { return gpuProbing_; }
    bool gpuChecked() const { return gpuChecked_; }
    bool gpuAvailable() const { return gpuAvailable_; }
    bool gpuSelectable() const;
    bool gpuActive() const;
    bool gpuToggleEnabled() const;
    QString gpuProbeError() const { return gpuProbeError_; }
    void finishGpuProbe(bool available, const QString& name, const QString& architecture,
                        const QString& error, qint64 elapsedMs = -1);
    bool searchUsesGpu() const { return searchUsesGpu_; }
    QString gpuDeviceName() const { return gpuDeviceName_; }
    QString gpuArchitecture() const { return gpuArchitecture_; }
    QString resourceText() const { return resourceText_; }
    int cpuPercent() const { return cpuPercent_; }
    int gpuPercent() const { return gpuPercent_; }
    int ramPercent() const { return ramPercent_; }

    // -- updates --
    QString updateState() const { return updateState_; }
    QString updateMessage() const { return updateMessage_; }
    QString latestVersion() const { return latestVersion_; }
    QString releaseUrl() const { return releaseUrl_; }

    // -- actions --
    Q_INVOKABLE void start();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void clearResults();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE bool setLocale(const QString& locale);
    Q_INVOKABLE void toggleTheme();
    Q_INVOKABLE bool resetPreferences();
    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE void clearFeedback();
    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void openLogFolder();
    Q_INVOKABLE void openUrl(const QString& url);
    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void openReleasesPage();
    Q_INVOKABLE QString runCommand(const QString& line);
    Q_INVOKABLE QVariantMap completeCommand(const QString& text, int cursor) const;
    Q_INVOKABLE QVariantMap biomeGrid(int x0, int z0, int x1, int z1, int cols, int rows);
    Q_INVOKABLE bool shutdown();

signals:
    void seedChanged();
    void platformChanged();
    void versionChanged();
    void modeChanged();
    void javaSearchModeChanged();
    void worldTypeChanged();
    void threadSettingChanged();
    void rangeChanged();
    void bedrockSimDistanceChanged();
    void darkChanged();
    void localeChanged();
    void stateChanged();
    void progressChanged();
    void hitsChanged();
    void coverageChanged();
    void progressLogChanged();
    void feedbackLogChanged();
    void logTextChanged();
    void logChanged();
    void terminalBufferChanged();
    void gpuChanged();
    void resourcesChanged();
    void updateStateChanged();

private:
    void pollJob();
    void resetSession();
    void appendProgressLog(const QString& line);
    void addFeedback(int level, const QString& message);
    void refreshGpuChanged();
    QString gpuNotifyKey() const;
    void refreshTerminalWelcome();
    void abandonGpuProbe();
    QString startBlockMessage(const QString& block) const;
    void initLogging();
    bool applyLogMode();
    void refreshLog(bool force);
    void setErrorKind(const QString& kind);
    void updateResourceUsage();
    void applyResourceUsage(double cpu, double gpu, double ram);
    void startGpuDetection();
    void applyUpdateReply(QNetworkReply* reply);
    QString seedError(const QString& text) const;
    SearchConfig buildConfig(bool* ok = nullptr) const;
    bool parseCenterRadius(qint64* cx, qint64* cz, qint64* rad) const;
    BlockBounds scopeBounds() const;
    void persistScope();
    void loadScope();
    QVariantMap coverageToVariant(const BedrockCoverage& c) const;

    SearchJob job_;
    bool running_ = false;
    bool cancelling_ = false;
    QString phase_ = QStringLiteral("idle");
    QString errorKind_;
    QString seed_;
    QString lastSearchedSeed_;
    int platform_ = 0;
    int versionId_ = 0;
    int versionIdJava_ = 0;
    int versionIdBedrock_ = 100;
    int mode_ = 0;
    QString centerX_ = QStringLiteral("0");
    QString centerZ_ = QStringLiteral("0");
    QString radius_ = QStringLiteral("262144");
    QString lowYMin_ = QStringLiteral("-64");
    QString maxResults_ = QStringLiteral("10");
    QString lowYMax_ = QStringLiteral("-40");
    int javaSearchMode_ = 0;
    int worldType_ = 0;
    int bedrockSimDistance_ = kDefaultBedrockSimDistance;
    int threadSetting_ = 0;   // 0 = auto (leave headroom for the UI)

    QVariantList hits_;
    QVariantMap coverage_;
    double progress_ = 0.0;
    qint64 processed_ = 0;
    qint64 total_ = 0;
    int liveHits_ = 0;
    double elapsed_ = 0.0;
    QElapsedTimer clock_;
    QTimer* pollTimer_ = nullptr;
    QTimer* resourceTimer_ = nullptr;

    bool dark_ = false;
    bool gpuEnabled_ = false;
    bool gpuProbing_ = false;
    bool gpuChecked_ = false;
    bool gpuAvailable_ = false;
    bool searchUsesGpu_ = false;
    QString gpuDeviceName_;
    QString gpuArchitecture_;
    QString gpuProbeError_;
    // Snapshot of every property notified by gpuChanged. Centralising the
    // comparison here means platform / search-tier / mode changes and probe
    // lifecycle transitions can never leave the GPU state UI stale (APP-01).
    QString lastGpuNotifyKey_;
    bool lastGpuActive_ = false;
    bool lastGpuSelectable_ = false;
    std::thread gpuProbeThread_;
    std::thread resourceThread_;
    std::shared_ptr<GpuProbeGate> gpuProbeGate_;
    std::uint64_t gpuProbeGeneration_ = 0;

    QString progressLog_;
    QString feedbackLog_;
    QStringList feedbackLogLines_;
    QString logText_;
    QString terminalBuffer_;
    // True until the first terminal command (or "clear"): only then may a
    // language switch rebuild the initial welcome text in place (APP-11).
    bool terminalWelcomeActive_ = true;
    QVariantList feedbackEntries_;
    int feedbackWarningCount_ = 0;
    int feedbackErrorCount_ = 0;
    bool logEnabled_ = false;
    int logMode_ = 0;     // 0 = brief, 1 = detailed
    int logFilter_ = 0;   // 0 = all, 1 = INFO+, 2 = WARN+, 3 = ERROR
    int logCount_ = 0;
    int logDropped_ = 0;
    QString logFile_;
    QString logError_;
    std::uint64_t logRevision_ = 0;
    QTimer* logTimer_ = nullptr;

    // hardware sampling
    std::unique_ptr<ResourceMonitor> monitor_;
    std::atomic<bool> resourceBusy_{false};
    QString resourceText_ = QStringLiteral("CPU — · GPU — · RAM —");
    int cpuPercent_ = -1;
    int gpuPercent_ = -1;
    int ramPercent_ = -1;

    // update checker
    QNetworkAccessManager* network_ = nullptr;
    QString updateState_ = QStringLiteral("idle");
    QString updateMessage_;
    QString latestVersion_;
    QString releaseUrl_;
    bool updateInFlight_ = false;

    int lastLogMilestone_ = -1;
    bool lastCoveragePhase_ = false;
};

}  // namespace witchfinder
