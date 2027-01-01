#include "app/cutefishbar.h"
#include "app/metricsbarrenderer.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

// The Cutefish menu bar item as the tray application runs it, with shell
// scripts in place of aqtruncat-cutefish: no Cutefish needed.
class TestCutefishBar : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QByteArray &body)
    {
        QFile file(m_dir.filePath(QStringLiteral("item.sh")));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            qFatal("cannot write the script");
        file.write("#!/bin/sh\necho run >> \"" + QFile::encodeName(m_dir.filePath(QStringLiteral("runs"))) + "\"\n" + body);
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return file.fileName();
    }
    int runs() const
    {
        QFile file(m_dir.filePath(QStringLiteral("runs")));
        return file.open(QIODevice::ReadOnly) ? int(file.readAll().count('\n')) : 0;
    }

private slots:
    void init() { QFile::remove(m_dir.filePath(QStringLiteral("runs"))); }

    void desktopNames()
    {
        QVERIFY(CutefishBar::isCutefish(QStringLiteral("Cutefish")));
        QVERIFY(CutefishBar::isCutefish(QStringLiteral("X:cutefish")));
        QVERIFY(!CutefishBar::isCutefish(QStringLiteral("KDE")));
        QVERIFY(!CutefishBar::isCutefish(QString()));
    }

    void shownOnlyOnceReadyAndUntilTurnedOff()
    {
        CutefishBar bar(script("[ \"$1\" = --managed ] || exit 9\nsleep 0.3\necho ready\nexec sleep 30\n"), 10);
        QSignalSpy shown(&bar, &CutefishBar::shownChanged);
        QVERIFY(!bar.isShown());
        bar.setEnabled(true);
        QVERIFY(!bar.isShown()); // started, not in the bar yet: the tray stays
        QTRY_VERIFY(bar.isShown());
        bar.setEnabled(false);
        QVERIFY(!bar.isShown());
        QCOMPARE(shown.size(), 2);
        bar.setEnabled(true); // and on again
        QTRY_VERIFY(bar.isShown());
        QCOMPARE(runs(), 2);
    }

    void contentIsWhatTheMetricsBarShows()
    {
        using namespace aqtruncat::metricsbar;
        Item cpu;
        cpu.id = QStringLiteral("cpu");
        cpu.label = cpu.shortLabel = QStringLiteral("CPU");
        cpu.shortValue = QStringLiteral("12%");
        cpu.detail = QStringLiteral("12.3 %");
        cpu.status = Status::Available;
        Item failed = cpu;
        failed.shortLabel = QStringLiteral("DSK↓");
        failed.status = Status::Error;

        const QByteArray line = CutefishBar::contentLine(QStringLiteral("AQTRunCat\nCPU: 12.3 %"), {cpu, failed});
        QCOMPARE(line.count('\n'), 1); // one message per line
        const QJsonObject content = QJsonDocument::fromJson(line).object();
        QCOMPARE(content.value(QStringLiteral("toolTip")).toString(), QStringLiteral("AQTRunCat\nCPU: 12.3 %"));
        const QJsonArray metrics = content.value(QStringLiteral("metrics")).toArray();
        QCOMPARE(metrics.size(), 2);
        QCOMPARE(metrics[0].toObject().value(QStringLiteral("caption")).toString(), QStringLiteral("CPU"));
        QCOMPARE(metrics[0].toObject().value(QStringLiteral("text")).toString(), QStringLiteral("12%"));
        QCOMPARE(metrics[1].toObject().value(QStringLiteral("text")).toString(), QString(ErrorText));
        // Metrics Bar off: the runner alone.
        QVERIFY(QJsonDocument::fromJson(CutefishBar::contentLine({}, {})).object().value(QStringLiteral("metrics")).toArray().isEmpty());
    }

    void contentReachesTheProgramAlsoAfterARestart()
    {
        const QString seen = m_dir.filePath(QStringLiteral("seen"));
        QFile::remove(seen);
        CutefishBar bar(script("echo ready\nwhile read -r line; do echo \"$line\" >> \"" + QFile::encodeName(seen) + "\"; done\n"), 10);
        auto lines = [&seen] {
            QFile file(seen);
            return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
        };
        bar.setContent(QStringLiteral("one"), {}); // before the start: sent with it
        bar.setEnabled(true);
        QTRY_COMPARE(lines(), 1);
        bar.setContent(QStringLiteral("one"), {}); // unchanged: not sent
        bar.setContent(QStringLiteral("two"), {});
        QTRY_COMPARE(lines(), 2);
        bar.setEnabled(false);
        bar.setEnabled(true); // the last content again
        QTRY_COMPARE(lines(), 3);
    }

    void requestsReachTheApplication()
    {
        CutefishBar bar(script("echo ready\necho dashboard\necho unknown\necho quit\nexec sleep 30\n"), 10);
        QSignalSpy dashboard(&bar, &CutefishBar::dashboardRequested);
        QSignalSpy quit(&bar, &CutefishBar::quitRequested);
        bar.setEnabled(true);
        QTRY_COMPARE(quit.size(), 1);
        QCOMPARE(dashboard.size(), 1);
    }

    void aCrashBringsTheTrayBackAndIsRetriedAFewTimes()
    {
        CutefishBar bar(script("echo ready\nsleep 0.1\nkill -9 $$\n"), 10);
        QSignalSpy shown(&bar, &CutefishBar::shownChanged);
        QTest::ignoreMessage(QtWarningMsg, "the Cutefish menu bar item does not run; the tray icon is used instead");
        bar.setEnabled(true);
        QTRY_COMPARE(shown.size(), 6); // three times on and off
        QTest::qWait(200);
        QCOMPARE(runs(), 3);
        QVERIFY(!bar.isShown());
    }

    void anUnsupportedCompositorIsNotRetried()
    {
        CutefishBar bar(script("exit 3\n"), 10);
        QTest::ignoreMessage(QtWarningMsg, "the Cutefish menu bar item does not run; the tray icon is used instead");
        bar.setEnabled(true);
        QTRY_COMPARE(runs(), 1);
        QTest::qWait(200);
        QCOMPARE(runs(), 1);
        QVERIFY(!bar.isShown());
    }

    void aMissingProgramLeavesTheTray()
    {
        CutefishBar bar(m_dir.filePath(QStringLiteral("missing")), 10);
        QTest::ignoreMessage(QtWarningMsg, "the Cutefish menu bar item does not run; the tray icon is used instead");
        bar.setEnabled(true);
        QTest::qWait(100);
        QVERIFY(!bar.isShown());
    }
};

QTEST_MAIN(TestCutefishBar)
#include "tst_cutefishbar.moc"
