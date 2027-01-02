#include "app/dashboardwindow.h"
#include "app/metricsampler.h"
#include "app/flowlayout.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QProgressBar>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QScrollArea>
#include <QRegularExpression>
#include <QPointer>
#include <QScrollBar>
#include <QTest>
#include <QTemporaryDir>

using namespace aqtruncat::metrics;

namespace {

template<typename T>
T *child(DashboardWindow &window, const char *name)
{
    T *result = window.findChild<T *>(QLatin1String(name));
    if (!result)
        qFatal("missing dashboard child: %s", name);
    return result;
}

SystemMetricsSnapshot populatedSnapshot()
{
    SystemMetricsSnapshot snapshot;
    snapshot.cpu.status = MetricStatus::okStatus();
    snapshot.cpu.usagePercent = 23.4;
    snapshot.cpu.logicalCpus = 8;

    MemoryInfo memory;
    memory.totalBytes = 32ull << 30;
    memory.usedBytes = 14ull << 30;
    memory.availableBytes = 18ull << 30;
    memory.usagePercent = 43.75;
    memory.swapPresent = true;
    memory.swapTotalBytes = 4ull << 30;
    memory.swapUsedBytes = 256ull << 20;
    memory.swapUsagePercent = 6.25;
    snapshot.memory.status = MetricStatus::okStatus();
    snapshot.memory.info = memory;

    snapshot.network.status = MetricStatus::okStatus();
    snapshot.network.downloadBytesPerSecond = 0.0;
    snapshot.network.uploadBytesPerSecond = 84.0 * 1024.0;

    StorageInfo root{"/", 200ull << 30, 120ull << 30, 70ull << 30, 63.2};
    StorageInfo home{"/home/alice", 900ull << 30, 360ull << 30, 500ull << 30, 41.9};
    snapshot.storage.push_back({MetricStatus::okStatus(), "/", root});
    snapshot.storage.push_back({MetricStatus::okStatus(), "/home/alice", home});

    snapshot.diskIo.status = MetricStatus::okStatus();
    snapshot.diskIo.readBytesPerSecond = 3.2 * 1024 * 1024;
    snapshot.diskIo.writeBytesPerSecond = 620.0 * 1024;
    return snapshot;
}

} // namespace


namespace groupfixture {
// A dice group as the service publishes it: the container, then children.
inline QList<aqtruncat::custommetrics::Source> dice()
{
    namespace cm = aqtruncat::custommetrics;
    QList<cm::Source> sources;
    cm::Source group;
    group.id = group.path = QStringLiteral("/m/dice/metric.json");
    group.type = cm::SourceType::Group;
    group.state = cm::State::Available;
    group.configuredId = QStringLiteral("dice-metrics");
    cm::Snapshot title;
    title.title = QStringLiteral("Dice Metrics");
    group.snapshot = title;
    sources.append(group);
    for (const int sides : {6, 20, 100}) {
        cm::Source child;
        child.id = child.path = QStringLiteral("/m/dice/d%1/metric.json").arg(sides);
        child.type = cm::SourceType::Command;
        child.parentId = group.id;
        child.configuredId = QStringLiteral("dice-metrics/d%1").arg(sides);
        child.state = cm::State::Available;
        cm::Snapshot snapshot;
        snapshot.title = QStringLiteral("D%1").arg(sides);
        snapshot.metricsBarValue = QString::number(sides / 2);
        snapshot.metrics = {{QStringLiteral("D%1").arg(sides), QString::number(sides / 2), 0.5}};
        snapshot.showBar = sides == 20;
        snapshot.lastUpdatedDate = QDateTime::fromString(QStringLiteral("2026-10-23T10:00:00Z"), Qt::ISODate);
        child.snapshot = snapshot;
        sources.append(child);
    }
    return sources;
}
}

class TestDashboard : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QApplication::setQuitOnLastWindowClosed(false);
    }

    void initialStateIsUnavailable()
    {
        DashboardWindow window("/home/alice");
        QCOMPARE(child<QLabel>(window, "cpuValue")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "memoryValue")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "networkDownload")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "diskRead")->text(), QStringLiteral("N/A"));
    }

    void displaysLiveMetrics()
    {
        DashboardWindow window("/home/alice");
        SystemMetricsSnapshot snapshot = populatedSnapshot();
        window.updateSnapshot(snapshot);
        QCOMPARE(child<QLabel>(window, "cpuValue")->text(), QStringLiteral("23.4 %"));
        QCOMPARE(child<QLabel>(window, "cpuTemperatureValue")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "cpuDetail")->text(), QStringLiteral("8 logical CPUs"));
        QCOMPARE(child<QProgressBar>(window, "cpuProgress")->value(), 234);
        QCOMPARE(child<QLabel>(window, "memoryValue")->text(), QStringLiteral("43.8 %"));
        QVERIFY(child<QLabel>(window, "memoryDetail")->text().contains(QStringLiteral("14.0 GiB / 32.0 GiB")));
        QCOMPARE(child<QLabel>(window, "swapValue")->text(), QStringLiteral("256.0 MiB / 4.0 GiB"));
        QCOMPARE(child<QLabel>(window, "networkDownload")->text(), QStringLiteral("↓ 0 B/s"));
        QCOMPARE(child<QLabel>(window, "networkUpload")->text(), QStringLiteral("↑ 84.0 KiB/s"));
        QCOMPARE(child<QLabel>(window, "rootStorageValue")->text(), QStringLiteral("63.2 %"));
        QCOMPARE(child<QLabel>(window, "homeStorageValue")->text(), QStringLiteral("41.9 %"));
        QCOMPARE(child<QLabel>(window, "diskRead")->text(), QStringLiteral("↓ 3.2 MiB/s"));
        QCOMPARE(child<QLabel>(window, "diskWrite")->text(), QStringLiteral("↑ 620.0 KiB/s"));
        snapshot.cpuTemperature.status = MetricStatus::okStatus();
        snapshot.cpuTemperature.celsius = 54.26;
        snapshot.cpuTemperature.sensor = "Package id 0";
        window.updateSnapshot(snapshot);
        QCOMPARE(child<QLabel>(window, "cpuTemperatureValue")->text(), QStringLiteral("54.3 °C"));
        QVERIFY(child<QLabel>(window, "cpuTemperatureDetail")->text().isEmpty());
    }

    void packageUpdateFailuresAreVisibleAndNotReportedAsFresh()
    {
        DashboardWindow window("/home/alice");
        SystemMetricsSnapshot s;
        s.packageUpdates.manager = "pacman";
        s.packageUpdates.lastSuccess = 1'800'000'000;
        s.packageUpdates.status = MetricStatus::error("==> ERROR: Cannot fetch updates");
        window.updateSnapshot(s);

        QCOMPARE(child<QLabel>(window, "packageUpdatesValue")->text(), QStringLiteral("Error"));
        QVERIFY(child<QLabel>(window, "packageUpdatesDetail")->text().contains(
            QStringLiteral("==> ERROR: Cannot fetch updates")));
        QVERIFY(child<QLabel>(window, "packageUpdatesDetail")->text().contains(
            QStringLiteral("last successful check")));
        QVERIFY(!child<QLabel>(window, "packageUpdatesDetail")->text().contains(QStringLiteral("checked ")));
        QVERIFY(!child<QLabel>(window, "packageUpdatesWarning")->isHidden());

        s.packageUpdates.status = MetricStatus::unavailable(
            "checkupdates is not installed (pacman-contrib). Install with: sudo pacman -S pacman-contrib");
        s.packageUpdates.lastSuccess.reset();
        window.updateSnapshot(s);
        QCOMPARE(child<QLabel>(window, "packageUpdatesValue")->text(), QStringLiteral("N/A"));
        QVERIFY(child<QLabel>(window, "packageUpdatesDetail")->text().contains(QStringLiteral("pacman-contrib")));
        QVERIFY(!child<QLabel>(window, "packageUpdatesWarning")->isHidden());
    }

    void f5SectionsShowValuesAndReasons()
    {
        DashboardWindow window("/home/alice");
        // Before any sample: waiting, no GPU card, no invented values.
        QCOMPARE(child<QLabel>(window, "gpuStatus")->text(), QStringLiteral("Waiting…"));
        QCOMPARE(child<QLabel>(window, "uptimeValue")->text(), QStringLiteral("N/A"));

        SystemMetricsSnapshot s = populatedSnapshot();
        s.uptime.status = MetricStatus::okStatus();
        s.uptime.seconds = 90061.0;
        s.kernel.status = MetricStatus::okStatus();
        s.kernel.info = KernelInfo{"Linux", "7.2.10-zen1-1-zen", "#1 ZEN SMP", "x86_64"};
        s.distribution.status = MetricStatus::okStatus();
        DistributionInfo d;
        d.prettyName = "Arch Linux";
        d.id = "arch";
        d.buildId = "rolling";
        d.source = "/etc/os-release";
        s.distribution.info = d;
        s.gpu.status = MetricStatus::okStatus();
        GpuDevice gpu;
        gpu.id = "0000:00:02.0";
        gpu.model = "Intel Iris Xe";
        gpu.driver = "i915";
        gpu.integrated = true;
        gpu.utilizationStatus = MetricStatus::okStatus();
        gpu.utilizationPercent = 37.5;
        gpu.utilizationMethod = "rc6-residency";
        gpu.memoryStatus = MetricStatus::unavailable("integrated GPU: it uses shared system memory");
        gpu.temperatureStatus = MetricStatus::unavailable("integrated GPU: no sensor of its own");
        s.gpu.devices = {gpu};
        s.fps.status = MetricStatus::unavailable("the MangoHud log has not been written for 12 s");
        s.fps.condition = FpsCondition::Stale;
        s.fps.lastFps = 58.7;
        s.packageUpdates.status = MetricStatus::okStatus();
        s.packageUpdates.manager = "pacman";
        s.packageUpdates.count = 3;
        s.packageUpdates.lastSuccess = 1'800'000'000;
        s.packageUpdates.metadataTime = 1'799'000'000;
        s.packageUpdates.metadataStale = true;
        s.flatpakUpdates.status = MetricStatus::unavailable("Flatpak is not installed");
        window.updateSnapshot(s);

        QCOMPARE(child<QLabel>(window, "uptimeValue")->text(), QStringLiteral("1d 1h 1m"));
        QCOMPARE(child<QLabel>(window, "kernelValue")->text(), QStringLiteral("7.2.10-zen1-1-zen"));
        QCOMPARE(child<QLabel>(window, "distributionValue")->text(), QStringLiteral("Arch Linux"));
        QVERIFY(child<QLabel>(window, "gpuStatus")->isHidden());
        QCOMPARE(child<QLabel>(window, "gpuTitle_0")->text(), QStringLiteral("Intel Iris Xe"));
        QCOMPARE(child<QLabel>(window, "gpuUtilization_0")->text(), QStringLiteral("37.5 %"));
        QVERIFY(!child<QProgressBar>(window, "gpuUtilizationProgress_0")->isHidden());
        QVERIFY(child<QLabel>(window, "gpuMemory_0")->isHidden());
        QVERIFY(child<QProgressBar>(window, "gpuMemoryProgress_0")->isHidden()); // no meaningless bar
        QVERIFY(child<QLabel>(window, "gpuTemperature_0")->isHidden());
        // Unavailable FPS is hidden; it is not a zero or stale-looking value.
        QVERIFY(child<QWidget>(window, "fpsRow")->isHidden());
        QCOMPARE(child<QLabel>(window, "packageUpdatesValue")->text(), QStringLiteral("3 updates"));
        QVERIFY(child<QLabel>(window, "packageUpdatesDetail")->text().contains(QLatin1String("out of date")));
        QVERIFY(!child<QLabel>(window, "packageUpdatesWarning")->isHidden());
        QCOMPARE(child<QLabel>(window, "flatpakUpdatesValue")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "flatpakUpdatesDetail")->text(), QStringLiteral("Flatpak is not installed"));

        // A second GPU appears (eGPU): the cards follow, in order.
        GpuDevice amd;
        amd.id = "0000:05:00.0";
        amd.model = "AMD Radeon";
        amd.utilizationStatus = MetricStatus::okStatus();
        amd.utilizationPercent = 10.0;
        amd.memoryStatus = MetricStatus::okStatus();
        amd.memoryUsedBytes = 1ull << 30;
        amd.memoryTotalBytes = 8ull << 30;
        amd.temperatureStatus = MetricStatus::okStatus();
        amd.temperatureCelsius = 48.4;
        s.gpu.devices.push_back(amd);
        window.updateSnapshot(s);
        QCOMPARE(child<QLabel>(window, "gpuTitle_1")->text(), QStringLiteral("AMD Radeon"));
        QCOMPARE(child<QLabel>(window, "gpuMemory_1")->text(), QStringLiteral("1.0 GiB / 8.0 GiB"));
        QCOMPARE(child<QProgressBar>(window, "gpuMemoryProgress_1")->value(), 125);
        QCOMPARE(child<QLabel>(window, "gpuTemperature_1")->text(), QStringLiteral("48 °C"));
        s.gpu.devices.clear();
        s.gpu.status = MetricStatus::unavailable("no GPU found");
        window.updateSnapshot(s);
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("gpuTitle_0")));
        QCOMPARE(child<QLabel>(window, "gpuStatus")->text(), QStringLiteral("no GPU found"));
    }

    void fpsSourceOffHidesFpsAndTheGamingSection()
    {
        DashboardWindow window("/home/alice");
        SystemMetricsSnapshot s = populatedSnapshot();
        s.uptime.status = MetricStatus::okStatus();
        s.uptime.seconds = 3600.0;
        s.fps.condition = FpsCondition::Disabled;
        s.fps.status = MetricStatus::unavailable("the FPS source is turned off");
        window.updateSnapshot(s);
        // OFF: no row, no "Disabled" placeholder, no empty Gaming section.
        QVERIFY(child<QWidget>(window, "fpsRow")->isHidden());
        QVERIFY(child<QWidget>(window, "gamingHeader")->isHidden());
        // Other built-in metrics are untouched.
        QVERIFY(!child<QWidget>(window, "uptimeRow")->isHidden());
        QCOMPARE(child<QLabel>(window, "uptimeValue")->text(), QStringLiteral("1h 0m"));
        QCOMPARE(child<QLabel>(window, "cpuValue")->text(), QStringLiteral("23.4 %"));

        // A source again (OFF → MangoHud): FPS is back, every condition with
        // its own status.
        const struct {
            FpsCondition condition;
            MetricStatus status;
        } visible[] = {
            {FpsCondition::Missing, MetricStatus::unavailable("MangoHud is not installed")},
            {FpsCondition::NotConfigured, MetricStatus::unavailable("MangoHud has no output_folder")},
            {FpsCondition::Inactive, MetricStatus::unavailable("no game is logging with MangoHud now")},
            {FpsCondition::Stale, MetricStatus::unavailable("the MangoHud log has not been written for 12 s")},
            {FpsCondition::Unsupported, MetricStatus::error("the MangoHud log has no frame-metrics header")},
        };
        for (const auto &c : visible) {
            s.fps.condition = c.condition;
            s.fps.status = c.status;
            window.updateSnapshot(s);
            if (c.status.state == MetricState::Unavailable) {
                QVERIFY(child<QWidget>(window, "fpsRow")->isHidden());
                QVERIFY(child<QWidget>(window, "gamingHeader")->isHidden());
            } else {
                QVERIFY(!child<QWidget>(window, "fpsRow")->isHidden());
                QVERIFY(!child<QWidget>(window, "gamingHeader")->isHidden());
                QCOMPARE(child<QLabel>(window, "fpsValue")->text(), QStringLiteral("N/A"));
                QCOMPARE(child<QLabel>(window, "fpsDetail")->text(), QString::fromStdString(c.status.message));
            }
        }
        s.fps.condition = FpsCondition::Measured;
        s.fps.status = MetricStatus::okStatus();
        s.fps.fps = 143.6;
        window.updateSnapshot(s);
        QCOMPARE(child<QLabel>(window, "fpsValue")->text(), QStringLiteral("144 FPS"));

        // MangoHud → OFF: hidden with the next snapshot.
        s.fps = {};
        s.fps.condition = FpsCondition::Disabled;
        window.updateSnapshot(s);
        QVERIFY(child<QWidget>(window, "fpsRow")->isHidden());
        QVERIFY(child<QWidget>(window, "gamingHeader")->isHidden());
    }

    void receivesSharedSamplerSnapshot()
    {
        DashboardWindow window("/home/alice");
        MetricsSources sources;
        sources.procRoot = "/definitely-not-present-aqtruncat";
        sources.sysRoot = "/definitely-not-present-aqtruncat";
        sources.storagePaths = {"/"};
        sources.statFilesystem = [](const std::string &, std::string *) -> std::optional<FilesystemStats> {
            return FilesystemStats{1, 1000, 500, 500};
        };
        MetricSampler sampler(nullptr, std::move(sources));
        connect(&sampler, &MetricSampler::snapshotReady, &window, &DashboardWindow::updateSnapshot);
        sampler.sampleNow();
        QCOMPARE(child<QLabel>(window, "cpuValue")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "rootStorageValue")->text(), QStringLiteral("50.0 %"));
    }

    void swapDisabledAndUnavailableSections()
    {
        DashboardWindow window("/home/alice");
        SystemMetricsSnapshot snapshot = populatedSnapshot();
        snapshot.memory.info->swapPresent = false;
        snapshot.network.status = MetricStatus::unavailable("no physical interface");
        snapshot.network.downloadBytesPerSecond.reset();
        snapshot.network.uploadBytesPerSecond.reset();
        snapshot.diskIo.status = MetricStatus::pending("first sample");
        snapshot.diskIo.readBytesPerSecond.reset();
        snapshot.diskIo.writeBytesPerSecond.reset();
        window.updateSnapshot(snapshot);
        QCOMPARE(child<QLabel>(window, "swapValue")->text(), QStringLiteral("Disabled"));
        QCOMPARE(child<QLabel>(window, "networkDownload")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "networkUpload")->text(), QStringLiteral("N/A"));
        QCOMPARE(child<QLabel>(window, "diskRead")->text(), QStringLiteral("Waiting…"));
        QCOMPARE(child<QLabel>(window, "diskWrite")->text(), QStringLiteral("Waiting…"));
    }

    void toggleAndCloseReuseTheSameWindow()
    {
        DashboardWindow window("/home/alice");
        QSignalSpy visibility(&window, &DashboardWindow::visibilityChanged);
        window.toggleVisible();
        QTRY_VERIFY(window.isVisible());
        window.toggleVisible();
        QTRY_VERIFY(!window.isVisible());
        window.toggleVisible();
        QTRY_VERIFY(window.isVisible());
        window.close();
        QTRY_VERIFY(!window.isVisible());
        window.toggleVisible();
        QTRY_VERIFY(window.isVisible());
        QVERIFY(visibility.count() >= 5);
    }

    void displaysCustomSnapshotsStatusesAndPreservesOrder()
    {
        DashboardWindow window("/home/alice");
        window.show(); // a hidden Dashboard defers custom card rebuilds
        aqtruncat::custommetrics::Snapshot snapshot;
        snapshot.title = QStringLiteral("Sensors");
        snapshot.symbol = QStringLiteral("🌡");
        snapshot.metricsBarValue = QStringLiteral("48°");
        snapshot.lastUpdatedDate = QDateTime::fromString(QStringLiteral("2026-06-05T04:50:40Z"), Qt::ISODate);
        snapshot.metrics = {{QStringLiteral("Temperature"), QStringLiteral("48.5 °C"), 0.485},
                            {QStringLiteral("Fan"), QStringLiteral("0 rpm"), std::nullopt}};
        aqtruncat::custommetrics::Source available;
        available.path = QStringLiteral("/tmp/sensors.json");
        available.state = aqtruncat::custommetrics::State::Available;
        available.snapshot = snapshot;
        aqtruncat::custommetrics::Source error;
        error.path = QStringLiteral("/tmp/broken.json");
        error.state = aqtruncat::custommetrics::State::Error;
        error.message = QStringLiteral("invalid JSON");

        window.updateCustomMetrics({available, error});
        QCOMPARE(child<QLabel>(window, "customTitle_0")->text(), QStringLiteral("🌡  Sensors"));
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("48.5 °C"));
        QCOMPARE(child<QLabel>(window, "customValue_0_1")->text(), QStringLiteral("0 rpm"));
        QCOMPARE(child<QProgressBar>(window, "customProgress_0_0")->value(), 485);
        QCOMPARE(child<QLabel>(window, "customStatus_1")->text(), QStringLiteral("Error: invalid JSON"));
        QVERIFY(window.findChild<QScrollArea *>(QStringLiteral("dashboardScroll")));

        // A refresh with a valid value keeps the settled presentation.
        available.state = aqtruncat::custommetrics::State::Pending;
        window.updateCustomMetrics({available});
        QVERIFY(child<QLabel>(window, "customStatus_0")->text().startsWith(QStringLiteral("Last updated: ")));
        available.state = aqtruncat::custommetrics::State::Unavailable;
        window.updateCustomMetrics({available});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Unavailable"));
        window.updateCustomMetrics({});
        // Empty sections are hidden with their heading.
        QVERIFY(child<QWidget>(window, "customMetricsHeader")->isHidden());
        QVERIFY(child<QWidget>(window, "customMetricsContainer")->isHidden());
        QVERIFY(child<QWidget>(window, "integrationsHeader")->isHidden());
    }

    // The window is as wide as its contents need (wide fonts, other styles):
    // no horizontal scrolling. Very long texts do not widen it without limit.
    void opensAsWideAsItsContents()
    {
        const QFont previous = QApplication::font();
        QFont wide = previous;
        wide.setPointSizeF(previous.pointSizeF() * 1.4);
        QApplication::setFont(wide);
        const auto restore = qScopeGuard([previous] { QApplication::setFont(previous); });
        DashboardWindow window("/home/alice");
        child<QLabel>(window, "memoryDetail")->setText(QStringLiteral("1006.1 MiB / 1006.1 GiB used, and more"));
        window.show();
        auto *scroll = child<QScrollArea>(window, "dashboardScroll");
        QTRY_VERIFY(window.width() > 380);
        QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        window.resize(200, 500);
        QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(), 0);

        // Contents that grow while the window is open.
        const int before = window.width();
        child<QLabel>(window, "memoryDetail")->setText(QStringLiteral("1006.1 MiB / 1006.1 GiB used, and some more"));
        QTRY_VERIFY(window.width() > before);
        QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(), 0);

        child<QLabel>(window, "memoryDetail")->setText(QString(500, u'x'));
        QTRY_VERIFY(scroll->horizontalScrollBar()->maximum() > 0);
        QVERIFY(window.minimumWidth() <= 640);
    }

    // A refresh replaces only the cards that show something new, in place:
    // the others stay (no flicker, no reflow) and the scroll position too.
    void refreshReplacesOnlyChangedCards()
    {
        DashboardWindow window("/home/alice");
        window.resize(400, 300);
        window.show();
        auto source = [](const QString &path, const QString &value, aqtruncat::custommetrics::State state) {
            aqtruncat::custommetrics::Snapshot snapshot;
            snapshot.title = QFileInfo(path).completeBaseName();
            snapshot.metrics = {{QStringLiteral("Value"), value, std::nullopt}};
            snapshot.lastUpdatedDate = QDateTime::fromString(QStringLiteral("2026-06-05T04:50:40Z"), Qt::ISODate);
            aqtruncat::custommetrics::Source result;
            result.id = result.path = path;
            result.state = state;
            result.snapshot = snapshot;
            return result;
        };
        using aqtruncat::custommetrics::State;
        window.updateCustomMetrics({source(QStringLiteral("/m/a.json"), QStringLiteral("1"), State::Available),
                                    source(QStringLiteral("/m/b.json"), QStringLiteral("2"), State::Available)});
        QPointer<QWidget> first = child<QWidget>(window, "customSource_0");
        QPointer<QWidget> second = child<QWidget>(window, "customSource_1");
        auto *scroll = child<QScrollArea>(window, "dashboardScroll");
        QApplication::processEvents();
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
        const int position = scroll->verticalScrollBar()->value();
        QVERIFY(position > 0);

        // A command run: Pending with the same value, then the same value again.
        window.updateCustomMetrics({source(QStringLiteral("/m/a.json"), QStringLiteral("1"), State::Available),
                                    source(QStringLiteral("/m/b.json"), QStringLiteral("2"), State::Pending)});
        window.updateCustomMetrics({source(QStringLiteral("/m/a.json"), QStringLiteral("1"), State::Available),
                                    source(QStringLiteral("/m/b.json"), QStringLiteral("2"), State::Available)});
        QCOMPARE(child<QWidget>(window, "customSource_0"), first.data());
        QCOMPARE(child<QWidget>(window, "customSource_1"), second.data());
        // A new value: only that card is rebuilt, at its place.
        window.updateCustomMetrics({source(QStringLiteral("/m/a.json"), QStringLiteral("1"), State::Available),
                                    source(QStringLiteral("/m/b.json"), QStringLiteral("3"), State::Available)});
        QCOMPARE(child<QWidget>(window, "customSource_0"), first.data());
        QVERIFY(second.isNull());
        QCOMPARE(child<QLabel>(window, "customValue_1_0")->text(), QStringLiteral("3"));
        QApplication::processEvents();
        QCOMPARE(scroll->verticalScrollBar()->value(), position);
    }

    // v2F1.5: a group is one card: its title, then each child as a compact
    // cell (title and value, a small bar only where showBar allows it) that
    // wraps; children are not cards of their own; without enabled children
    // the group is not shown.
    void groupIsOneCompactCard()
    {
        DashboardWindow window("/home/alice");
        window.resize(220, 400);
        window.show();
        namespace cm = aqtruncat::custommetrics;
        QList<cm::Source> sources = groupfixture::dice();
        window.updateCustomMetrics(sources);
        QCOMPARE(child<QLabel>(window, "customTitle_0")->text(), QStringLiteral("Dice Metrics"));
        QVERIFY(child<QWidget>(window, "customGroup_0"));
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("customSource_1"))); // no card per child
        QCOMPARE(child<QLabel>(window, "customChildValue_0_0")->text(), QStringLiteral("3"));
        QCOMPARE(child<QLabel>(window, "customChildValue_0_1")->text(), QStringLiteral("10"));
        QCOMPARE(child<QLabel>(window, "customChildValue_0_2")->text(), QStringLiteral("50"));
        QVERIFY(!window.findChild<QProgressBar *>(QStringLiteral("customChildProgress_0_0")));
        QVERIFY(window.findChild<QProgressBar *>(QStringLiteral("customChildProgress_0_1")));  // D20: showBar true
        QVERIFY(child<QWidget>(window, "customChild_0_0")->toolTip().startsWith(QStringLiteral("Last updated: ")));
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("customChildIcon_0_0"))); // the group's icon: not repeated

        // A child with an icon of its own shows it before its title.
        cm::IconReference own{cm::IconType::Theme, QStringLiteral("dialog-information"), QStringLiteral("dialog-information")};
        sources[2].snapshot->icon = own;
        window.updateCustomMetrics(sources);
        QVERIFY(window.findChild<QLabel *>(QStringLiteral("customChildIcon_0_1")));
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("customChildIcon_0_0")));
        sources[2].snapshot->icon.reset();
        // The cells are side by side in a FlowLayout, which wraps them
        // onto more lines when the width is not enough.
        QVERIFY(dynamic_cast<FlowLayout *>(child<QWidget>(window, "customGroupCells_0")->layout()));
        QWidget host;
        auto *flow = new FlowLayout(&host, 10, 4);
        for (int i = 0; i < 3; ++i) {
            auto *cell = new QLabel(QStringLiteral("D%1 99").arg(i), &host);
            cell->setFixedSize(50, 20);
            flow->addWidget(cell);
        }
        flow->setGeometry(QRect(0, 0, 400, 100));
        QCOMPARE(flow->itemAt(2)->geometry().y(), 0);           // wide: one line
        QCOMPARE(flow->heightForWidth(400), 20);
        flow->setGeometry(QRect(0, 0, 120, 100));
        QCOMPARE(flow->itemAt(1)->geometry().topLeft(), QPoint(60, 0));
        QCOMPARE(flow->itemAt(2)->geometry().topLeft(), QPoint(0, 24)); // narrow: wrapped
        QCOMPARE(flow->heightForWidth(120), 44);

        // A child failing: its own error mark and "—", the others unchanged.
        sources[2].state = cm::State::Error;
        sources[2].message = QStringLiteral("Command exited with status 1.");
        window.updateCustomMetrics(sources);
        QVERIFY(window.findChild<QLabel *>(QStringLiteral("customChildError_0_1")));
        QCOMPARE(child<QLabel>(window, "customChildValue_0_1")->text(), QStringLiteral("—"));
        QCOMPARE(child<QWidget>(window, "customChild_0_1")->toolTip(), QStringLiteral("Error: Command exited with status 1."));
        QCOMPARE(child<QLabel>(window, "customChildValue_0_0")->text(), QStringLiteral("3"));

        // v2F1.6: warnings under the group's title and under a cell (the
        // child's own, then a value outside its range); the metric works.
        sources[0].warnings = {QStringLiteral("icon file /m/dice/dice.svg does not exist")};
        sources[1].warnings = {QStringLiteral("icon \"roll\" is not in any installed icon theme")};
        sources[1].snapshot->metrics.first().warning = true;
        sources[1].snapshot->metrics.first().detail = QStringLiteral("outside the range 0–1");
        window.updateCustomMetrics(sources);
        const auto texts = [&](const char *name) {
            QStringList list;
            for (const QLabel *text : child<QWidget>(window, name)->findChildren<QLabel *>())
                if (!text->text().isEmpty())
                    list.append(text->text());
            return list;
        };
        QCOMPARE(texts("customSourceWarning_0_0"), QStringList{QStringLiteral("icon file /m/dice/dice.svg does not exist")});
        QCOMPARE(texts("customChildWarning_0_0_0"), QStringList{QStringLiteral("icon \"roll\" is not in any installed icon theme")});
        QCOMPARE(texts("customChildWarning_0_0_1"), QStringList{QStringLiteral("outside the range 0–1")});
        QCOMPARE(child<QLabel>(window, "customChildValue_0_0")->text(), QStringLiteral("3"));
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("customChildWarning_0_1_0")));
        sources[0].warnings.clear();
        sources[1].warnings.clear();
        sources[1].snapshot->metrics.first().warning = false;
        sources[1].snapshot->metrics.first().detail.clear();
        window.updateCustomMetrics(sources);
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("customSourceWarning_0_0")));
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("customChildWarning_0_0_0")));

        // Disabled children are left out; none left: no card at all.
        sources[1].enabled = false;
        window.updateCustomMetrics(sources);
        QCOMPARE(child<QLabel>(window, "customChildValue_0_0")->text(), QStringLiteral("—")); // D20 (failed) first now
        for (int i : {2, 3})
            sources[i].enabled = false;
        window.updateCustomMetrics(sources);
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("customGroup_0")));
        QVERIFY(child<QWidget>(window, "customMetricsHeader")->isHidden());
    }

    // v2F1.4: display.showBar false: value, title and status stay, the bar
    // is not there at all; true without a normalized value invents none.
    void showBarFalseHidesOnlyTheBar()
    {
        DashboardWindow window("/home/alice");
        window.show();
        namespace cm = aqtruncat::custommetrics;
        cm::Snapshot snapshot;
        snapshot.title = QStringLiteral("Dice");
        snapshot.metrics = {{QStringLiteral("D20"), QStringLiteral("12"), 0.6}, {QStringLiteral("Text"), QStringLiteral("high"), std::nullopt}};
        snapshot.lastUpdatedDate = QDateTime::fromString(QStringLiteral("2026-06-05T04:50:40Z"), Qt::ISODate);
        cm::Source source;
        source.id = source.path = QStringLiteral("/m/dice.json");
        source.state = cm::State::Available;
        source.snapshot = snapshot;
        window.updateCustomMetrics({source});
        QVERIFY(window.findChild<QProgressBar *>(QStringLiteral("customProgress_0_0"))); // legacy: a bar
        QVERIFY(!window.findChild<QProgressBar *>(QStringLiteral("customProgress_0_1"))); // text: none
        const int withBar = child<QWidget>(window, "customSource_0")->sizeHint().height();

        source.snapshot->showBar = false;
        window.updateCustomMetrics({source});
        QVERIFY(!window.findChild<QProgressBar *>(QStringLiteral("customProgress_0_0")));
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("12"));
        QCOMPARE(child<QLabel>(window, "customTitle_0")->text(), QStringLiteral("Dice"));
        QVERIFY(child<QLabel>(window, "customStatus_0")->text().startsWith(QStringLiteral("Last updated: ")));
        QVERIFY(child<QWidget>(window, "customSource_0")->sizeHint().height() < withBar); // no empty room

        // Warnings and Unavailable stay as they are without a bar.
        source.state = cm::State::Error;
        source.message = QStringLiteral("Command exited with status 1.");
        window.updateCustomMetrics({source});
        QVERIFY(window.findChild<QLabel *>(QStringLiteral("customError_0")));
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("—"));
        QVERIFY(!window.findChild<QProgressBar *>(QStringLiteral("customProgress_0_0")));
        source.state = cm::State::Unavailable;
        source.message = QStringLiteral("not running");
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Unavailable"));
        QVERIFY(!window.findChild<QProgressBar *>(QStringLiteral("customProgress_0_0")));

        // true: as before (a bar only where there is a normalized value).
        source.state = cm::State::Available;
        source.snapshot->showBar = true;
        window.updateCustomMetrics({source});
        QVERIFY(window.findChild<QProgressBar *>(QStringLiteral("customProgress_0_0")));
        QVERIFY(!window.findChild<QProgressBar *>(QStringLiteral("customProgress_0_1")));
    }

    // v2F1.2: a disabled source has no card (nor a status line).
    void disabledCustomMetricHasNoCard()
    {
        DashboardWindow window("/home/alice");
        window.show();
        aqtruncat::custommetrics::Source disabled;
        disabled.path = QStringLiteral("/tmp/off.json");
        disabled.enabled = false;
        disabled.state = aqtruncat::custommetrics::State::Unavailable;
        disabled.message = QStringLiteral("Disabled.");
        window.updateCustomMetrics({disabled});
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("customStatus_0")));
        QVERIFY(child<QWidget>(window, "customMetricsHeader")->isHidden());
        disabled.enabled = true;
        window.updateCustomMetrics({disabled});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Unavailable"));
    }

    void integrationsAndCustomMetricsAreSeparateSections()
    {
        DashboardWindow window("/home/alice");
        window.show();
        auto source = [](const QString &path, const QString &title, const QString &integration) {
            aqtruncat::custommetrics::Snapshot snapshot;
            snapshot.title = title;
            snapshot.lastUpdatedDate = QDateTime::currentDateTimeUtc();
            snapshot.metrics.append({QStringLiteral("Value"), QStringLiteral("1"), std::nullopt});
            aqtruncat::custommetrics::Source result;
            result.id = path;
            result.path = path;
            result.state = aqtruncat::custommetrics::State::Available;
            result.integration = integration;
            result.snapshot = snapshot;
            return result;
        };
        // Service order: a user metric, the provider, a legacy M6 snapshot
        // whose title is the same as the provider's.
        const auto mine = source(QStringLiteral("/m/temperature/metric.json"), QStringLiteral("Temperature"), {});
        const auto claude = source(QStringLiteral("/m/claude-code/metric.json"), QStringLiteral("Claude Code"),
                                   QStringLiteral("claude-code"));
        const auto lookalike = source(QStringLiteral("/m/claude.json"), QStringLiteral("Claude Code"), {});
        window.updateCustomMetrics({mine, claude, lookalike});

        auto *integrations = child<QWidget>(window, "integrationsContainer");
        auto *custom = child<QWidget>(window, "customMetricsContainer");
        QVERIFY(!child<QWidget>(window, "integrationsHeader")->isHidden());
        QVERIFY(!child<QWidget>(window, "customMetricsHeader")->isHidden());
        QCOMPARE(child<QLabel>(window, "integrationsHeader")->text(), QStringLiteral("Integrations"));
        // Integrations first; each card exactly once, in its own section.
        QCOMPARE(child<QLabel>(window, "customTitle_0")->text(), QStringLiteral("Claude Code"));
        QCOMPARE(child<QWidget>(window, "customSource_0")->parentWidget(), integrations);
        QCOMPARE(child<QLabel>(window, "customTitle_1")->text(), QStringLiteral("Temperature"));
        QCOMPARE(child<QWidget>(window, "customSource_1")->parentWidget(), custom);
        QCOMPARE(child<QLabel>(window, "customTitle_2")->text(), QStringLiteral("Claude Code"));
        QCOMPARE(child<QWidget>(window, "customSource_2")->parentWidget(), custom);
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("customSource_3")));
        QCOMPARE(integrations->findChildren<QWidget *>(QRegularExpression(QStringLiteral("^customSource_"))).size(), 1);
        QCOMPARE(custom->findChildren<QWidget *>(QRegularExpression(QStringLiteral("^customSource_"))).size(), 2);

        // A warning item gets the warning icon; the others do not.
        auto warned = claude;
        aqtruncat::custommetrics::Item stale{QStringLiteral("Current session (5h)"), QStringLiteral("Out of date"), std::nullopt};
        stale.warning = true;
        stale.detail = QStringLiteral("The window reset at 13:29; no newer report yet");
        warned.snapshot->metrics = {stale, {QStringLiteral("Week"), QStringLiteral("7% used"), 0.07}};
        window.updateCustomMetrics({warned});
        auto *icon = child<QLabel>(window, "customWarning_0_0");
        QVERIFY(!icon->pixmap().isNull());
        QCOMPARE(icon->toolTip(), stale.detail);
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("customWarning_0_1")));
        // v2F1.6: the source's own warning (a missing icon) under its values.
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("customSourceWarning_0_0")));
        warned.warnings = {QStringLiteral("icon file /m/claude.svg does not exist")};
        window.updateCustomMetrics({warned});
        const QWidget *line = child<QWidget>(window, "customSourceWarning_0_0");
        QVERIFY(line->findChildren<QLabel *>().size() == 2);
        QCOMPARE(line->findChildren<QLabel *>().last()->text(), QStringLiteral("icon file /m/claude.svg does not exist"));
        QVERIFY(!line->findChildren<QLabel *>().first()->pixmap().isNull());

        // Only the provider: the Custom Metrics heading disappears.
        window.updateCustomMetrics({claude});
        QVERIFY(!child<QWidget>(window, "integrationsHeader")->isHidden());
        QVERIFY(child<QWidget>(window, "customMetricsHeader")->isHidden());
        // Only user metrics: no Integrations heading.
        window.updateCustomMetrics({mine, lookalike});
        QVERIFY(child<QWidget>(window, "integrationsHeader")->isHidden());
        QVERIFY(!child<QWidget>(window, "customMetricsHeader")->isHidden());

        // A hidden Dashboard applies the classification when shown.
        window.hide();
        window.updateCustomMetrics({claude});
        window.show();
        QVERIFY(child<QWidget>(window, "customMetricsHeader")->isHidden());
        QCOMPARE(child<QWidget>(window, "customSource_0")->parentWidget(), integrations);
    }

    void manyCustomSnapshotsStayInsideScrollableDashboard()
    {
        DashboardWindow window("/home/alice");
        window.show(); // a hidden Dashboard defers custom card rebuilds
        QList<aqtruncat::custommetrics::Source> sources;
        for (int i = 0; i < 30; ++i) {
            aqtruncat::custommetrics::Snapshot snapshot;
            snapshot.title = QStringLiteral("Metric %1").arg(i);
            snapshot.lastUpdatedDate = QDateTime::currentDateTimeUtc();
            snapshot.metrics.append({QStringLiteral("Value"), QString::number(i), std::nullopt});
            aqtruncat::custommetrics::Source source;
            source.path = QStringLiteral("/tmp/%1.json").arg(i);
            source.state = aqtruncat::custommetrics::State::Available;
            source.snapshot = snapshot;
            sources.append(source);
        }
        window.updateCustomMetrics(sources);
        QVERIFY(window.findChild<QWidget *>(QStringLiteral("customSource_29")));
        QVERIFY(window.findChild<QScrollArea *>(QStringLiteral("dashboardScroll"))->widgetResizable());
    }

    void structuredIconUsesFallbackWithoutInvalidatingMetric()
    {
        QTemporaryDir temporary;
        const QString brokenIcon = temporary.filePath(QStringLiteral("broken.svg"));
        QFile broken(brokenIcon);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        QCOMPARE(broken.write("not an image"), qint64(12));
        broken.close();

        DashboardWindow window("/home/alice");
        window.show(); // a hidden Dashboard defers custom card rebuilds
        aqtruncat::custommetrics::Snapshot snapshot;
        snapshot.title = QStringLiteral("Command metric");
        snapshot.icon = aqtruncat::custommetrics::IconReference{
            aqtruncat::custommetrics::IconType::File,
            QStringLiteral("./broken.svg"), brokenIcon};
        snapshot.metrics.append({QStringLiteral("Command metric"), QStringLiteral("23.4"), std::nullopt});
        snapshot.metricsBarValue = QStringLiteral("23.4");
        snapshot.lastUpdatedDate = QDateTime::currentDateTimeUtc();
        aqtruncat::custommetrics::Source source;
        source.path = QStringLiteral("/tmp/package/metric.json");
        source.type = aqtruncat::custommetrics::SourceType::Command;
        source.state = aqtruncat::custommetrics::State::Available;
        source.snapshot = snapshot;
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customTitle_0")->text(), QStringLiteral("Command metric"));
        QVERIFY(!child<QLabel>(window, "customIcon_0")->pixmap().isNull());
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("23.4"));
    }

    void commandRefreshDoesNotFlickerToWaiting()
    {
        namespace cm = aqtruncat::custommetrics;
        DashboardWindow window("/home/alice");
        window.show(); // a hidden Dashboard defers custom card rebuilds
        cm::Snapshot skeleton;
        skeleton.title = QStringLiteral("Temperature");
        cm::Source source;
        source.id = QStringLiteral("/tmp/package/metric.json");
        source.path = source.id;
        source.type = cm::SourceType::Command;

        // First execution: no valid value yet.
        source.state = cm::State::Pending;
        source.message = QStringLiteral("Waiting for the first command result.");
        source.snapshot = skeleton;
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Waiting…"));
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("customValue_0_0")));

        cm::Snapshot first = skeleton;
        first.metrics.append({QStringLiteral("Temperature"), QStringLiteral("23.4"), std::nullopt});
        first.lastUpdatedDate = QDateTime::fromString(QStringLiteral("2026-10-16T10:00:00Z"), Qt::ISODate);
        source.state = cm::State::Available;
        source.message.clear();
        source.snapshot = first;
        window.updateCustomMetrics({source});
        const QString firstFooter = child<QLabel>(window, "customStatus_0")->text();
        QVERIFY(firstFooter.startsWith(QStringLiteral("Last updated: ")));

        // Refresh running: internally Pending, visually unchanged.
        source.state = cm::State::Pending;
        source.message = QStringLiteral("Command is running.");
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("23.4"));
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), firstFooter);
        QVERIFY(child<QLabel>(window, "customStatus_0")->toolTip().isEmpty());

        // Successful refresh replaces the value.
        cm::Snapshot second = first;
        second.metrics.first().formattedValue = QStringLiteral("24.1");
        second.lastUpdatedDate = QDateTime::fromString(QStringLiteral("2026-10-16T10:05:00Z"), Qt::ISODate);
        source.state = cm::State::Available;
        source.message.clear();
        source.snapshot = second;
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("24.1"));
        QVERIFY(child<QLabel>(window, "customStatus_0")->text() != firstFooter);

        // v2F1.3: a failed refresh is a warning with its reason, and the
        // retained value is not presented as current ("—"); the next
        // refresh keeps showing the error until it settles.
        source.state = cm::State::Error;
        source.message = QStringLiteral("Command exited with status 1.");
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Error: Command exited with status 1."));
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("—"));
        QCOMPARE(child<QLabel>(window, "customError_0")->toolTip(), QStringLiteral("Command exited with status 1."));
        source.state = cm::State::Pending;
        source.message = QStringLiteral("Command is running.");
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Error: Command exited with status 1."));
        QCOMPARE(child<QLabel>(window, "customStatus_0")->toolTip(),
                 QStringLiteral("Command exited with status 1."));

        // Exit 69: intentionally Unavailable, no error indicator, value kept.
        source.state = cm::State::Unavailable;
        source.message = QStringLiteral("tool is not installed");
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Unavailable"));
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("customError_0")));
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("24.1"));

        // A redefinition resets to a skeleton: first execution again.
        source.state = cm::State::Pending;
        source.message = QStringLiteral("Waiting for the first command result.");
        source.snapshot = skeleton;
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Waiting…"));
    }

    void hiddenDashboardTracksSettledStateForDeferredRebuild()
    {
        namespace cm = aqtruncat::custommetrics;
        DashboardWindow window("/home/alice");
        cm::Snapshot snapshot;
        snapshot.title = QStringLiteral("Hidden");
        snapshot.metrics.append({QStringLiteral("Hidden"), QStringLiteral("1"), std::nullopt});
        cm::Source source;
        source.id = QStringLiteral("/tmp/hidden/metric.json");
        source.path = source.id;
        source.type = cm::SourceType::Command;
        source.snapshot = snapshot;
        source.state = cm::State::Error;
        source.message = QStringLiteral("timeout");
        window.updateCustomMetrics({source});
        source.state = cm::State::Pending;
        source.message = QStringLiteral("Command is running.");
        window.updateCustomMetrics({source});
        window.show();
        QCOMPARE(child<QLabel>(window, "customStatus_0")->text(), QStringLiteral("Error: timeout"));
    }

    void hiddenDashboardDefersCustomRebuildUntilShown()
    {
        DashboardWindow window("/home/alice");
        aqtruncat::custommetrics::Snapshot snapshot;
        snapshot.title = QStringLiteral("Deferred");
        snapshot.metrics.append({QStringLiteral("Deferred"), QStringLiteral("1"), std::nullopt});
        aqtruncat::custommetrics::Source source;
        source.path = QStringLiteral("/tmp/deferred.json");
        source.state = aqtruncat::custommetrics::State::Available;
        source.snapshot = snapshot;

        window.updateCustomMetrics({source});
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("customValue_0_0")));
        source.snapshot->metrics.first().formattedValue = QStringLiteral("2");
        window.updateCustomMetrics({source});
        window.show();
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("2"));

        source.snapshot->metrics.first().formattedValue = QStringLiteral("3");
        window.updateCustomMetrics({source});
        QCOMPARE(child<QLabel>(window, "customValue_0_0")->text(), QStringLiteral("3"));
    }
};

QTEST_MAIN(TestDashboard)
#include "tst_dashboard.moc"
