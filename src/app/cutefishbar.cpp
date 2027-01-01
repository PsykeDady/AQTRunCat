#include "cutefishbar.h"

#include "customsymbol.h"
#include "metricsbarpresenter.h"
#include "metricsbarrenderer.h"

#include <QCoreApplication>
#include <QBuffer>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>

#include <csignal>
#include <sys/prctl.h>

namespace {

// In a row, each soon after its start: then it is left off until the setting
// or AQTRunCat is turned on again.
constexpr int MaxFailures = 3;
constexpr qint64 StableMs = 60000;
constexpr int StopMs = 2000;
// aqtruncat-cutefish's exit status without native items in the compositor.
constexpr int ExitUnsupported = 3;

const QString ApplicationName = QStringLiteral("io.github.psykedady.AQTRunCat.Tray");
// A started application needs a moment to own its name.
constexpr qint64 StartGraceMs = 5000;

} // namespace

CutefishBar::CutefishBar(QString executable, int retryMs, QObject *parent)
    : QObject(parent)
    , m_executable(executable.isEmpty() ? findExecutable() : std::move(executable))
{
    m_process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    // It must not outlive AQTRunCat, even one that crashed.
    m_process.setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGTERM); });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &CutefishBar::readOutput);
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        ended(status != QProcess::NormalExit || code != ExitUnsupported);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            ended(false);
    });
    m_retry.setSingleShot(true);
    m_retry.setInterval(retryMs);
    connect(&m_retry, &QTimer::timeout, this, &CutefishBar::start);
}

CutefishBar::~CutefishBar()
{
    m_enabled = false;
    m_process.disconnect(this);
    stop();
}

bool CutefishBar::isCutefish(const QString &currentDesktop)
{
    return currentDesktop.split(u':').contains(QLatin1String("Cutefish"), Qt::CaseInsensitive);
}

QString CutefishBar::findExecutable()
{
    const QFileInfo file(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("aqtruncat-cutefish")));
    return file.isFile() && file.isExecutable() ? file.absoluteFilePath() : QString();
}

bool CutefishBar::isAvailable()
{
    return isCutefish(qEnvironmentVariable("XDG_CURRENT_DESKTOP")) && !findExecutable().isEmpty();
}

void CutefishBar::announceApplication()
{
    QDBusConnection::sessionBus().registerService(ApplicationName);
}

void CutefishBar::ensureApplication()
{
    static QElapsedTimer started;
    if (started.isValid() && started.elapsed() < StartGraceMs)
        return;
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus || bus->isServiceRegistered(ApplicationName))
        return;
    started.start();
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {}))
        qWarning("cannot start AQTRunCat for the Cutefish menu bar item");
}

void CutefishBar::setEnabled(bool enabled)
{
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    m_failures = 0;
    if (enabled)
        start();
    else
        stop();
}

QByteArray CutefishBar::contentLine(const QString &toolTip, const QList<aqtruncat::metricsbar::Item> &items)
{
    constexpr int IconPixels = 32;
    QJsonArray metrics;
    for (const aqtruncat::metricsbar::Item &item : items) {
        const aqtruncat::metricsbar::IconContent content = aqtruncat::metricsbar::iconContentFor(item);
        QJsonObject metric{{QStringLiteral("caption"), content.caption},
                           {QStringLiteral("text"), content.text},
                           {QStringLiteral("toolTip"), MetricsBarPresenter::toolTipFor(item)}};
        if (content.icon) {
            QByteArray png;
            QBuffer buffer(&png);
            buffer.open(QIODevice::WriteOnly);
            if (customSymbolIcon(content.icon).pixmap(QSize(IconPixels, IconPixels), 1.0).save(&buffer, "PNG"))
                metric.insert(QStringLiteral("icon"), QString::fromLatin1(png.toBase64()));
        }
        metrics.append(metric);
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("toolTip"), toolTip}, {QStringLiteral("metrics"), metrics}})
               .toJson(QJsonDocument::Compact) + '\n';
}

void CutefishBar::setContent(const QString &toolTip, const QList<aqtruncat::metricsbar::Item> &items)
{
    QByteArray line = contentLine(toolTip, items);
    if (line == m_content)
        return;
    m_content = std::move(line);
    if (m_process.state() != QProcess::NotRunning)
        m_process.write(m_content);
}

void CutefishBar::start()
{
    if (!m_enabled || m_executable.isEmpty() || m_process.state() != QProcess::NotRunning)
        return;
    m_running.start();
    m_process.start(m_executable, {QStringLiteral("--managed")}, QIODevice::ReadWrite);
    m_process.write(m_content);
}

void CutefishBar::stop()
{
    m_retry.stop();
    if (m_process.state() != QProcess::NotRunning) {
        m_process.terminate();
        if (!m_process.waitForFinished(StopMs)) {
            m_process.kill();
            m_process.waitForFinished(StopMs);
        }
    }
    setShown(false);
}

void CutefishBar::readOutput()
{
    while (m_process.canReadLine()) {
        const QByteArray word = m_process.readLine().trimmed();
        if (word == "ready")
            setShown(true);
        else if (word == "dashboard")
            emit dashboardRequested();
        else if (word == "quit")
            emit quitRequested();
    }
}

void CutefishBar::ended(bool retry)
{
    setShown(false);
    if (!m_enabled)
        return;
    if (m_running.elapsed() >= StableMs)
        m_failures = 0;
    ++m_failures;
    if (retry && m_failures < MaxFailures) {
        m_retry.start();
        return;
    }
    qWarning("the Cutefish menu bar item does not run; the tray icon is used instead");
}

void CutefishBar::setShown(bool shown)
{
    if (shown == m_shown)
        return;
    m_shown = shown;
    emit shownChanged(shown);
}
