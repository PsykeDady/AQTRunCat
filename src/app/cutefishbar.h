#pragma once

#include "metricsbarmodel.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Runs aqtruncat-cutefish (cutefish/), AQTRunCat's native item in Cutefish's
// menu bar, while the setting is on. The tray icon gives way only once the
// item is really shown, and comes back whenever it is not (turned off, not
// supported by the compositor, crashed): there is always exactly one.
class CutefishBar : public QObject
{
    Q_OBJECT

public:
    // executable: empty for the installed one (findExecutable()).
    explicit CutefishBar(QString executable = {}, int retryMs = 2000, QObject *parent = nullptr);
    ~CutefishBar() override;

    // A Cutefish session with the program installed.
    static bool isAvailable();
    static bool isCutefish(const QString &currentDesktop);
    // Next to this executable; empty when it is not there.
    static QString findExecutable();

    // Only the tray application runs the item. It owns a name on the session
    // bus, so that Settings, another process, can tell whether it is there.
    static void announceApplication();
    // Starts it unless it runs: the switch in Settings has an effect at once.
    static void ensureApplication();

    void setEnabled(bool enabled);
    // What to show next to the runner: the same items, captions, values and
    // tooltips as the tray's Metrics Bar.
    void setContent(const QString &toolTip, const QList<aqtruncat::metricsbar::Item> &items);
    static QByteArray contentLine(const QString &toolTip, const QList<aqtruncat::metricsbar::Item> &items);
    bool isShown() const { return m_shown; }

signals:
    void shownChanged(bool shown);
    void dashboardRequested();
    void quitRequested();

private:
    void start();
    void stop();
    void readOutput();
    void ended(bool retry);
    void setShown(bool shown);

    const QString m_executable;
    QProcess m_process;
    QTimer m_retry;
    QElapsedTimer m_running;
    QByteArray m_content;
    int m_failures = 0;
    bool m_enabled = false;
    bool m_shown = false;
};
